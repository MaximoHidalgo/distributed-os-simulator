#include "filesystem.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#define FIRMA_FILESYSTEM "FAT32_TRAIN"

#define FAT_LIBRE      0x00000000
#define FAT_FIN        0x0FFFFFFF
#define FAT_RESERVADO  0x0FFFFFFE

#define ESTADO_LIBRE      0
#define ESTADO_OCUPADO    1

struct t_filesystem {
    int fd;
    char* path;

    uint32_t cant_bloques;
    uint32_t tam_bloque;
    uint32_t bloques_directorio;

    uint32_t bloques_fat;
    uint32_t bloque_inicio_fat;
    uint32_t bloque_inicio_directorio;
    uint32_t bloque_inicio_datos;

    uint32_t* fat;
    t_entrada_directorio* directorio;

    t_journal* journal;
    pthread_mutex_t mutex;
    uint32_t retardo_acceso_bloque;
    t_log* logger;
};

/* ============================================================
 * Utilidades internas
 * ============================================================ */

static uint32_t calcular_bloques_fat(uint32_t cant_bloques, uint32_t tam_bloque) {
    uint32_t bytes_fat = cant_bloques * sizeof(uint32_t);
    return (bytes_fat + tam_bloque - 1) / tam_bloque;
}

static uint32_t calcular_cantidad_entradas(uint32_t tam_bloque, uint32_t bloques_directorio) {
    uint32_t bytes_directorio = tam_bloque * bloques_directorio;
    return bytes_directorio / sizeof(t_entrada_directorio);
}

static off_t obtener_offset_bloque(t_filesystem* filesystem, uint32_t numero_bloque) {
    return (off_t) numero_bloque * filesystem->tam_bloque;
}

static bool numero_bloque_valido(t_filesystem* filesystem, uint32_t numero_bloque) {
    return filesystem != NULL && numero_bloque < filesystem->cant_bloques;
}

/* ============================================================
 * Bloques
 * ============================================================ */

static bool escribir_bloque(t_filesystem* filesystem, uint32_t numero_bloque, const void* datos) {
    if (!numero_bloque_valido(filesystem, numero_bloque))
        return false;

    off_t offset = obtener_offset_bloque(filesystem, numero_bloque);

    ssize_t escritos = pwrite(
        filesystem->fd,
        datos,
        filesystem->tam_bloque,
        offset
    );

    return escritos == (ssize_t) filesystem->tam_bloque;
}

static bool leer_bloque(t_filesystem* filesystem, uint32_t numero_bloque, void* datos) {
    if (!numero_bloque_valido(filesystem, numero_bloque))
        return false;

    off_t offset = obtener_offset_bloque(filesystem, numero_bloque);

    ssize_t leidos = pread(
        filesystem->fd,
        datos,
        filesystem->tam_bloque,
        offset
    );

    return leidos == (ssize_t) filesystem->tam_bloque;
}

/* ============================================================
 * Superbloque
 * ============================================================ */

static bool inicializar_superbloque(
    t_filesystem* filesystem,
    uint32_t cant_bloques,
    uint32_t tam_bloque,
    uint32_t bloques_directorio
) {
    char* bloque = calloc(1, tam_bloque);

    if (bloque == NULL)
        return false;

    t_superbloque* superbloque = (t_superbloque*) bloque;

    memcpy(superbloque->firma, FIRMA_FILESYSTEM, sizeof(superbloque->firma));

    superbloque->tam_bloque = tam_bloque;
    superbloque->cant_bloques = cant_bloques;
    superbloque->bloques_directorio = bloques_directorio;

    bool resultado = escribir_bloque(filesystem, 0, bloque);

    free(bloque);

    return resultado;
}

static bool cargar_superbloque(
    t_filesystem* filesystem,
    t_superbloque* superbloque
) {
    char* bloque = calloc(1, filesystem->tam_bloque);

    if (bloque == NULL)
        return false;

    ssize_t leidos = pread(
        filesystem->fd,
        bloque,
        filesystem->tam_bloque,
        0
    );

    if (leidos != (ssize_t) filesystem->tam_bloque) {
        free(bloque);
        return false;
    }

    memcpy(superbloque, bloque, sizeof(t_superbloque));

    free(bloque);

    return true;
}

static bool validar_superbloque(
    t_superbloque* superbloque,
    uint32_t cant_bloques,
    uint32_t tam_bloque,
    uint32_t bloques_directorio
) {
    if (memcmp(superbloque->firma, FIRMA_FILESYSTEM, 11) != 0)
        return false;

    if (superbloque->tam_bloque != tam_bloque)
        return false;

    if (superbloque->cant_bloques != cant_bloques)
        return false;

    if (superbloque->bloques_directorio != bloques_directorio)
        return false;

    return true;
}

/* ============================================================
 * FAT
 * ============================================================ */

static bool inicializar_fat(t_filesystem* filesystem) {
    uint32_t total_fat = filesystem->cant_bloques;

    filesystem->fat = calloc(total_fat, sizeof(uint32_t));

    if (filesystem->fat == NULL)
        return false;

    for (uint32_t i = 0; i < filesystem->bloque_inicio_datos; i++)
        filesystem->fat[i] = FAT_RESERVADO;

    for (uint32_t i = filesystem->bloque_inicio_datos; i < total_fat; i++)
        filesystem->fat[i] = FAT_LIBRE;

    return true;
}

static bool cargar_fat(t_filesystem* filesystem) {
    if (filesystem->fat == NULL)
        return false;

    size_t bytes_fat = filesystem->cant_bloques * sizeof(uint32_t);
    size_t bytes_leidos = 0;

    char* buffer = calloc(1, filesystem->tam_bloque);

    if (buffer == NULL)
        return false;

    for (uint32_t bloque = 0; bloque < filesystem->bloques_fat; bloque++) {
        if (!leer_bloque(
                filesystem,
                filesystem->bloque_inicio_fat + bloque,
                buffer
            )) {
            free(buffer);
            return false;
        }

        size_t restante = bytes_fat - bytes_leidos;
        size_t copiar = restante < filesystem->tam_bloque
            ? restante
            : filesystem->tam_bloque;

        memcpy(
            ((char*) filesystem->fat) + bytes_leidos,
            buffer,
            copiar
        );

        bytes_leidos += copiar;

        if (bytes_leidos >= bytes_fat)
            break;
    }

    free(buffer);

    return true;
}

static bool guardar_fat(t_filesystem* filesystem) {
    size_t bytes_fat = filesystem->cant_bloques * sizeof(uint32_t);
    size_t bytes_escritos = 0;

    char* buffer = calloc(1, filesystem->tam_bloque);

    if (buffer == NULL)
        return false;

    for (uint32_t bloque = 0; bloque < filesystem->bloques_fat; bloque++) {
        memset(buffer, 0, filesystem->tam_bloque);

        size_t restante = bytes_fat - bytes_escritos;
        size_t copiar = restante < filesystem->tam_bloque
            ? restante
            : filesystem->tam_bloque;

        memcpy(
            buffer,
            ((char*) filesystem->fat) + bytes_escritos,
            copiar
        );

        if (!escribir_bloque(
                filesystem,
                filesystem->bloque_inicio_fat + bloque,
                buffer
            )) {
            free(buffer);
            return false;
        }

        bytes_escritos += copiar;

        if (bytes_escritos >= bytes_fat)
            break;
    }

    free(buffer);

    return true;
}

/* ============================================================
 * Directorio
 * ============================================================ */

static bool inicializar_directorio(t_filesystem* filesystem) {
    uint32_t cantidad_entradas = calcular_cantidad_entradas(
        filesystem->tam_bloque,
        filesystem->bloques_directorio
    );

    filesystem->directorio = calloc(
        cantidad_entradas,
        sizeof(t_entrada_directorio)
    );

    return filesystem->directorio != NULL;
}

static bool cargar_directorio(t_filesystem* filesystem) {
    uint32_t cantidad_entradas = calcular_cantidad_entradas(
        filesystem->tam_bloque,
        filesystem->bloques_directorio
    );

    if (filesystem->directorio == NULL)
        filesystem->directorio = calloc(
            cantidad_entradas,
            sizeof(t_entrada_directorio)
        );

    if (filesystem->directorio == NULL)
        return false;

    size_t bytes_directorio =
        cantidad_entradas * sizeof(t_entrada_directorio);

    size_t bytes_leidos = 0;

    char* buffer = calloc(1, filesystem->tam_bloque);

    if (buffer == NULL)
        return false;

    for (uint32_t bloque = 0;
         bloque < filesystem->bloques_directorio;
         bloque++) {

        if (!leer_bloque(
                filesystem,
                filesystem->bloque_inicio_directorio + bloque,
                buffer
            )) {
            free(buffer);
            return false;
        }

        size_t restante = bytes_directorio - bytes_leidos;
        size_t copiar = restante < filesystem->tam_bloque
            ? restante
            : filesystem->tam_bloque;

        memcpy(
            ((char*) filesystem->directorio) + bytes_leidos,
            buffer,
            copiar
        );

        bytes_leidos += copiar;

        if (bytes_leidos >= bytes_directorio)
            break;
    }

    free(buffer);

    return true;
}

static bool guardar_directorio(t_filesystem* filesystem) {
    uint32_t cantidad_entradas = calcular_cantidad_entradas(
        filesystem->tam_bloque,
        filesystem->bloques_directorio
    );

    size_t bytes_directorio =
        cantidad_entradas * sizeof(t_entrada_directorio);

    size_t bytes_escritos = 0;

    char* buffer = calloc(1, filesystem->tam_bloque);

    if (buffer == NULL)
        return false;

    for (uint32_t bloque = 0;
         bloque < filesystem->bloques_directorio;
         bloque++) {

        memset(buffer, 0, filesystem->tam_bloque);

        size_t restante = bytes_directorio - bytes_escritos;
        size_t copiar = restante < filesystem->tam_bloque
            ? restante
            : filesystem->tam_bloque;

        memcpy(
            buffer,
            ((char*) filesystem->directorio) + bytes_escritos,
            copiar
        );

        if (!escribir_bloque(
                filesystem,
                filesystem->bloque_inicio_directorio + bloque,
                buffer
            )) {
            free(buffer);
            return false;
        }

        bytes_escritos += copiar;

        if (bytes_escritos >= bytes_directorio)
            break;
    }

    free(buffer);

    return true;
}

/* ============================================================
 * Metadata
 * ============================================================ */

bool filesystem_guardar_metadata(t_filesystem* filesystem) {
    if (filesystem == NULL)
        return false;

    if (!guardar_fat(filesystem))
        return false;

    if (!guardar_directorio(filesystem))
        return false;

    return fsync(filesystem->fd) == 0;
}

/* ============================================================
 * Inicialización
 * ============================================================ */

t_filesystem* filesystem_inicializar(
    const char* path,
    uint32_t cant_bloques,
    uint32_t tam_bloque,
    uint32_t bloques_directorio
) {
    if (path == NULL ||
        cant_bloques == 0 ||
        tam_bloque == 0 ||
        bloques_directorio == 0) {
        return NULL;
    }

    t_filesystem* filesystem = calloc(1, sizeof(t_filesystem));

    if (filesystem == NULL)
        return NULL;

    filesystem->path = strdup(path);
    filesystem->cant_bloques = cant_bloques;
    filesystem->tam_bloque = tam_bloque;
    filesystem->bloques_directorio = bloques_directorio;

    filesystem->bloque_inicio_fat = 1;

    filesystem->bloques_fat = calcular_bloques_fat(
        cant_bloques,
        tam_bloque
    );

    filesystem->bloque_inicio_directorio =
        filesystem->bloque_inicio_fat +
        filesystem->bloques_fat;

    filesystem->bloque_inicio_datos =
        filesystem->bloque_inicio_directorio +
        bloques_directorio;

    if (filesystem->bloque_inicio_datos >= cant_bloques) {
        free(filesystem->path);
        free(filesystem);
        return NULL;
    }

    bool archivo_nuevo = access(path, F_OK) != 0;

    filesystem->fd = open(
        path,
        O_RDWR | O_CREAT,
        0666
    );

    if (filesystem->fd == -1) {
        free(filesystem->path);
        free(filesystem);
        return NULL;
    }

    off_t tamanio_esperado =
        (off_t) cant_bloques * tam_bloque;

    if (archivo_nuevo) {
        if (ftruncate(filesystem->fd, tamanio_esperado) == -1) {
            close(filesystem->fd);
            free(filesystem->path);
            free(filesystem);
            return NULL;
        }

        if (!inicializar_superbloque(
                filesystem,
                cant_bloques,
                tam_bloque,
                bloques_directorio
            )) {
            filesystem_destruir(filesystem);
            return NULL;
        }

        if (!inicializar_fat(filesystem)) {
            filesystem_destruir(filesystem);
            return NULL;
        }

        if (!inicializar_directorio(filesystem)) {
            filesystem_destruir(filesystem);
            return NULL;
        }

        if (!filesystem_guardar_metadata(filesystem)) {
            filesystem_destruir(filesystem);
            return NULL;
        }

        return filesystem;
    }

    struct stat st;

    if (fstat(filesystem->fd, &st) == -1 ||
        st.st_size != tamanio_esperado) {

        filesystem_destruir(filesystem);
        return NULL;
    }

    t_superbloque superbloque;

    if (!cargar_superbloque(filesystem, &superbloque)) {
        filesystem_destruir(filesystem);
        return NULL;
    }

    if (!validar_superbloque(
            &superbloque,
            cant_bloques,
            tam_bloque,
            bloques_directorio
        )) {
        filesystem_destruir(filesystem);
        return NULL;
    }

    filesystem->fat = calloc(
        cant_bloques,
        sizeof(uint32_t)
    );

    if (filesystem->fat == NULL) {
        filesystem_destruir(filesystem);
        return NULL;
    }

    if (!cargar_fat(filesystem)) {
        filesystem_destruir(filesystem);
        return NULL;
    }

    if (!cargar_directorio(filesystem)) {
        filesystem_destruir(filesystem);
        return NULL;
    }

    return filesystem;
}

/* ============================================================
 * Destrucción
 * ============================================================ */

void filesystem_destruir(t_filesystem* filesystem) {
    if (filesystem == NULL)
        return;

    if (filesystem->fd != -1)
        close(filesystem->fd);

    free(filesystem->path);
    free(filesystem->fat);
    free(filesystem->directorio);
    free(filesystem);
}

/* ============================================================
 * Búsqueda de entradas
 * ============================================================ */

static int buscar_entrada_directorio(
    t_filesystem* filesystem,
    const char* nombre
) {
    uint32_t cantidad_entradas = calcular_cantidad_entradas(
        filesystem->tam_bloque,
        filesystem->bloques_directorio
    );

    for (uint32_t i = 0; i < cantidad_entradas; i++) {
        if (filesystem->directorio[i].estado == ESTADO_OCUPADO &&
            strncmp(
                filesystem->directorio[i].nombre,
                nombre,
                sizeof(filesystem->directorio[i].nombre)
            ) == 0) {

            return (int) i;
        }
    }

    return -1;
}

static int filesystem_buscar_entrada_libre(
    t_filesystem* filesystem
) {
    uint32_t cantidad_entradas = calcular_cantidad_entradas(
        filesystem->tam_bloque,
        filesystem->bloques_directorio
    );

    for (uint32_t i = 0; i < cantidad_entradas; i++) {
        if (filesystem->directorio[i].estado == ESTADO_LIBRE)
            return (int) i;
    }

    return -1;
}

/* ============================================================
 * FAT - cadenas
 * ============================================================ */

static void liberar_cadena_fat(
    t_filesystem* filesystem,
    uint32_t bloque_inicial
) {
    if (bloque_inicial == 0)
        return;

    uint32_t actual = bloque_inicial;

    while (
        actual >= filesystem->bloque_inicio_datos &&
        actual < filesystem->cant_bloques
    ) {
        uint32_t siguiente = filesystem->fat[actual];

        filesystem->fat[actual] = FAT_LIBRE;

        if (siguiente == FAT_FIN)
            break;

        if (siguiente == FAT_LIBRE ||
            siguiente == FAT_RESERVADO ||
            siguiente >= filesystem->cant_bloques) {
            break;
        }

        actual = siguiente;
    }
}

static bool reservar_bloques(
    t_filesystem* filesystem,
    uint32_t cantidad,
    uint32_t* bloques
) {
    if (cantidad == 0)
        return true;

    uint32_t encontrados = 0;

    for (
        uint32_t i = filesystem->bloque_inicio_datos;
        i < filesystem->cant_bloques && encontrados < cantidad;
        i++
    ) {
        if (filesystem->fat[i] == FAT_LIBRE) {
            bloques[encontrados] = i;
            encontrados++;
        }
    }

    if (encontrados < cantidad)
        return false;

    for (uint32_t i = 0; i < cantidad; i++) {
        filesystem->fat[bloques[i]] = FAT_FIN;

        if (i > 0)
            filesystem->fat[bloques[i - 1]] = bloques[i];
    }

    return true;
}

/* ============================================================
 * Checkpoints - escritura
 * ============================================================ */

static bool escribir_contenido_en_bloques(
    t_filesystem* filesystem,
    const uint32_t* bloques,
    uint32_t cantidad_bloques,
    const void* contenido,
    uint32_t tamanio
) {
    const char* datos = contenido;
    uint32_t restante = tamanio;

    char* bloque = calloc(1, filesystem->tam_bloque);

    if (bloque == NULL)
        return false;

    for (uint32_t i = 0; i < cantidad_bloques; i++) {
        memset(bloque, 0, filesystem->tam_bloque);

        uint32_t copiar = restante < filesystem->tam_bloque
            ? restante
            : filesystem->tam_bloque;

        if (copiar > 0) {
            memcpy(
                bloque,
                datos + ((size_t) i * filesystem->tam_bloque),
                copiar
            );

            restante -= copiar;
        }

        if (!escribir_bloque(
                filesystem,
                bloques[i],
                bloque
            )) {
            free(bloque);
            return false;
        }
    }

    free(bloque);

    return restante == 0;
}

bool filesystem_guardar_checkpoint(
    t_filesystem* filesystem,
    const char* nombre,
    const void* contenido,
    uint32_t tamanio
) {
    if (filesystem == NULL ||
        nombre == NULL ||
        (tamanio > 0 && contenido == NULL)) {
        return false;
    }

    if (strlen(nombre) >= 23)
        return false;

    int indice = buscar_entrada_directorio(filesystem, nombre);

    bool existe = indice != -1;

    if (!existe) {
        indice = filesystem_buscar_entrada_libre(filesystem);

        if (indice == -1)
            return false;
    }

    t_entrada_directorio* entrada =
        &filesystem->directorio[indice];

    uint32_t bloques_necesarios =
        tamanio == 0
            ? 0
            : (tamanio + filesystem->tam_bloque - 1) /
              filesystem->tam_bloque;

    uint32_t* nuevos_bloques = NULL;

    if (bloques_necesarios > 0) {
        nuevos_bloques = malloc(
            bloques_necesarios * sizeof(uint32_t)
        );

        if (nuevos_bloques == NULL)
            return false;

        if (!reservar_bloques(
                filesystem,
                bloques_necesarios,
                nuevos_bloques
            )) {
            free(nuevos_bloques);
            return false;
        }

        if (!escribir_contenido_en_bloques(
                filesystem,
                nuevos_bloques,
                bloques_necesarios,
                contenido,
                tamanio
            )) {
            for (uint32_t i = 0; i < bloques_necesarios; i++)
                filesystem->fat[nuevos_bloques[i]] = FAT_LIBRE;

            free(nuevos_bloques);
            return false;
        }
    }

    uint32_t bloque_anterior = entrada->bloque_inicial;

    if (existe)
        liberar_cadena_fat(filesystem, bloque_anterior);

    memset(entrada, 0, sizeof(t_entrada_directorio));

    entrada->estado = ESTADO_OCUPADO;

    strncpy(
        entrada->nombre,
        nombre,
        sizeof(entrada->nombre) - 1
    );

    entrada->tamanio = tamanio;

    entrada->bloque_inicial =
        bloques_necesarios > 0
            ? nuevos_bloques[0]
            : 0;

    free(nuevos_bloques);

    return filesystem_guardar_metadata(filesystem);
}

/* ============================================================
 * Checkpoints - lectura
 * ============================================================ */

bool filesystem_cargar_checkpoint(
    t_filesystem* filesystem,
    const char* nombre,
    void** contenido,
    uint32_t* tamanio
) {
    if (filesystem == NULL ||
        nombre == NULL ||
        contenido == NULL ||
        tamanio == NULL) {
        return false;
    }

    int indice = buscar_entrada_directorio(filesystem, nombre);

    if (indice == -1)
        return false;

    t_entrada_directorio* entrada =
        &filesystem->directorio[indice];

    *tamanio = entrada->tamanio;

    if (*tamanio == 0) {
        *contenido = NULL;
        return true;
    }

    char* datos = malloc(*tamanio);

    if (datos == NULL)
        return false;

    uint32_t restante = *tamanio;
    uint32_t actual = entrada->bloque_inicial;
    uint32_t offset = 0;

    char* bloque = malloc(filesystem->tam_bloque);

    if (bloque == NULL) {
        free(datos);
        return false;
    }

    while (restante > 0) {
        if (!numero_bloque_valido(filesystem, actual) ||
            actual < filesystem->bloque_inicio_datos) {
            free(bloque);
            free(datos);
            return false;
        }

        if (!leer_bloque(
                filesystem,
                actual,
                bloque
            )) {
            free(bloque);
            free(datos);
            return false;
        }

        uint32_t copiar = restante < filesystem->tam_bloque
            ? restante
            : filesystem->tam_bloque;

        memcpy(
            datos + offset,
            bloque,
            copiar
        );

        offset += copiar;
        restante -= copiar;

        if (restante == 0)
            break;

        uint32_t siguiente = filesystem->fat[actual];

        if (siguiente == FAT_FIN ||
            siguiente == FAT_LIBRE ||
            siguiente == FAT_RESERVADO) {
            free(bloque);
            free(datos);
            return false;
        }

        actual = siguiente;
    }

    free(bloque);

    *contenido = datos;

    return true;
}

/* ============================================================
 * Checkpoints - eliminación
 * ============================================================ */

bool filesystem_eliminar_checkpoint(
    t_filesystem* filesystem,
    const char* nombre
) {
    if (filesystem == NULL || nombre == NULL)
        return false;

    int indice = buscar_entrada_directorio(filesystem, nombre);

    if (indice == -1)
        return false;

    t_entrada_directorio* entrada =
        &filesystem->directorio[indice];

    liberar_cadena_fat(
        filesystem,
        entrada->bloque_inicial
    );

    memset(
        entrada,
        0,
        sizeof(t_entrada_directorio)
    );

    return filesystem_guardar_metadata(filesystem);
}