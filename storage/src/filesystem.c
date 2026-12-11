#define _GNU_SOURCE

#include "filesystem.h"
#include "journal.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FIRMA_FILESYSTEM "FAT32_TRAIN"
#define FAT_LIBRE 0x00000000
#define FAT_FIN 0x0FFFFFFF
#define FAT_RESERVADO 0x0FFFFFFE
#define ESTADO_LIBRE 0
#define ESTADO_OCUPADO 1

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
    uint32_t retardo_acceso_bloque;
    t_journal* journal;
    t_log* logger;
    t_filesystem_error ultimo_error;
    pthread_mutex_t mutex;
};

static uint32_t calcular_bloques_fat(uint32_t cant_bloques, uint32_t tam_bloque) {
    uint32_t bytes = cant_bloques * sizeof(uint32_t);
    return (bytes + tam_bloque - 1) / tam_bloque;
}

static uint32_t cantidad_entradas(t_filesystem* fs) {
    return (fs->tam_bloque * fs->bloques_directorio) / sizeof(t_entrada_directorio);
}

static off_t offset_bloque(t_filesystem* fs, uint32_t bloque) {
    return (off_t) bloque * fs->tam_bloque;
}

static void retardo_bloque(t_filesystem* fs) {
    if (fs->retardo_acceso_bloque > 0)
        usleep(fs->retardo_acceso_bloque * 1000);
}

static bool escribir_bloque(t_filesystem* fs, uint32_t bloque, const void* datos) {
    if (fs == NULL || datos == NULL || bloque >= fs->cant_bloques)
        return false;

    retardo_bloque(fs);
    return pwrite(fs->fd, datos, fs->tam_bloque, offset_bloque(fs, bloque)) == (ssize_t) fs->tam_bloque;
}

static bool leer_bloque(t_filesystem* fs, uint32_t bloque, void* datos) {
    if (fs == NULL || datos == NULL || bloque >= fs->cant_bloques)
        return false;

    retardo_bloque(fs);
    return pread(fs->fd, datos, fs->tam_bloque, offset_bloque(fs, bloque)) == (ssize_t) fs->tam_bloque;
}

static bool guardar_superbloque(t_filesystem* fs) {
    char* bloque = calloc(1, fs->tam_bloque);

    if (bloque == NULL)
        return false;

    t_superbloque* sb = (t_superbloque*) bloque;
    memcpy(sb->firma, FIRMA_FILESYSTEM, sizeof(sb->firma));
    sb->tam_bloque = fs->tam_bloque;
    sb->cant_bloques = fs->cant_bloques;
    sb->bloques_directorio = fs->bloques_directorio;

    bool ok = escribir_bloque(fs, 0, bloque);
    free(bloque);
    return ok;
}

static bool cargar_superbloque(t_filesystem* fs, t_superbloque* sb) {
    char* bloque = calloc(1, fs->tam_bloque);

    if (bloque == NULL)
        return false;

    bool ok = leer_bloque(fs, 0, bloque);

    if (ok)
        memcpy(sb, bloque, sizeof(t_superbloque));

    free(bloque);
    return ok;
}

static bool validar_superbloque(t_filesystem* fs, t_superbloque* sb) {
    return memcmp(sb->firma, FIRMA_FILESYSTEM, 11) == 0 &&
           sb->tam_bloque == fs->tam_bloque &&
           sb->cant_bloques == fs->cant_bloques &&
           sb->bloques_directorio == fs->bloques_directorio;
}

static bool inicializar_fat(t_filesystem* fs) {
    fs->fat = calloc(fs->cant_bloques, sizeof(uint32_t));

    if (fs->fat == NULL)
        return false;

    for (uint32_t i = 0; i < fs->bloque_inicio_datos; i++)
        fs->fat[i] = FAT_RESERVADO;

    return true;
}

static bool cargar_fat(t_filesystem* fs) {
    size_t total = fs->cant_bloques * sizeof(uint32_t);
    size_t offset = 0;
    char* bloque = malloc(fs->tam_bloque);

    if (bloque == NULL)
        return false;

    for (uint32_t i = 0; i < fs->bloques_fat && offset < total; i++) {
        if (!leer_bloque(fs, fs->bloque_inicio_fat + i, bloque)) {
            free(bloque);
            return false;
        }

        size_t copiar = total - offset;

        if (copiar > fs->tam_bloque)
            copiar = fs->tam_bloque;

        memcpy((char*) fs->fat + offset, bloque, copiar);
        offset += copiar;
    }

    free(bloque);
    return offset == total;
}

static bool guardar_fat(t_filesystem* fs) {
    size_t total = fs->cant_bloques * sizeof(uint32_t);
    size_t offset = 0;
    char* bloque = calloc(1, fs->tam_bloque);

    if (bloque == NULL)
        return false;

    for (uint32_t i = 0; i < fs->bloques_fat && offset < total; i++) {
        memset(bloque, 0, fs->tam_bloque);

        size_t copiar = total - offset;

        if (copiar > fs->tam_bloque)
            copiar = fs->tam_bloque;

        memcpy(bloque, (char*) fs->fat + offset, copiar);

        if (!escribir_bloque(fs, fs->bloque_inicio_fat + i, bloque)) {
            free(bloque);
            return false;
        }

        offset += copiar;
    }

    free(bloque);
    return offset == total;
}

static bool inicializar_directorio(t_filesystem* fs) {
    fs->directorio = calloc(cantidad_entradas(fs), sizeof(t_entrada_directorio));
    return fs->directorio != NULL;
}

static bool cargar_directorio(t_filesystem* fs) {
    size_t total = cantidad_entradas(fs) * sizeof(t_entrada_directorio);
    size_t offset = 0;
    char* bloque = malloc(fs->tam_bloque);

    if (bloque == NULL)
        return false;

    if (fs->directorio == NULL) {
        fs->directorio = calloc(cantidad_entradas(fs), sizeof(t_entrada_directorio));

        if (fs->directorio == NULL) {
            free(bloque);
            return false;
        }
    }

    for (uint32_t i = 0; i < fs->bloques_directorio && offset < total; i++) {
        if (!leer_bloque(fs, fs->bloque_inicio_directorio + i, bloque)) {
            free(bloque);
            return false;
        }

        size_t copiar = total - offset;

        if (copiar > fs->tam_bloque)
            copiar = fs->tam_bloque;

        memcpy((char*) fs->directorio + offset, bloque, copiar);
        offset += copiar;
    }

    free(bloque);
    return offset == total;
}

static bool guardar_directorio(t_filesystem* fs) {
    size_t total = cantidad_entradas(fs) * sizeof(t_entrada_directorio);
    size_t offset = 0;
    char* bloque = calloc(1, fs->tam_bloque);

    if (bloque == NULL)
        return false;

    for (uint32_t i = 0; i < fs->bloques_directorio && offset < total; i++) {
        memset(bloque, 0, fs->tam_bloque);
        size_t copiar = total - offset;

        if (copiar > fs->tam_bloque)
            copiar = fs->tam_bloque;

        memcpy(bloque, (char*) fs->directorio + offset, copiar);

        if (!escribir_bloque(fs, fs->bloque_inicio_directorio + i, bloque)) {
            free(bloque);
            return false;
        }

        offset += copiar;
    }

    free(bloque);
    return offset == total;
}

bool filesystem_guardar_metadata(t_filesystem* fs) {
    if (fs == NULL)
        return false;

    return guardar_fat(fs) && guardar_directorio(fs) && fsync(fs->fd) == 0;
}

static int buscar_entrada(t_filesystem* fs, const char* nombre) {
    for (uint32_t i = 0; i < cantidad_entradas(fs); i++) {
        if (fs->directorio[i].estado == ESTADO_OCUPADO &&
            strncmp(fs->directorio[i].nombre, nombre, sizeof(fs->directorio[i].nombre)) == 0)
            return i;
    }

    return -1;
}

static int buscar_entrada_libre(t_filesystem* fs) {
    for (uint32_t i = 0; i < cantidad_entradas(fs); i++) {
        if (fs->directorio[i].estado == ESTADO_LIBRE)
            return i;
    }

    return -1;
}

static void liberar_cadena(uint32_t* fat, uint32_t cantidad, uint32_t inicio, uint32_t inicio_datos) {
    if (inicio == 0)
        return;

    uint32_t actual = inicio;

    while (actual >= inicio_datos && actual < cantidad) {
        uint32_t siguiente = fat[actual];
        fat[actual] = FAT_LIBRE;

        if (siguiente == FAT_FIN || siguiente == FAT_LIBRE ||
            siguiente == FAT_RESERVADO || siguiente >= cantidad)
            break;

        actual = siguiente;
    }
}

static bool reservar_bloques(t_filesystem* fs, uint32_t* fat, uint32_t cantidad, uint32_t* bloques) {
    uint32_t encontrados = 0;

    for (uint32_t i = fs->bloque_inicio_datos; i < fs->cant_bloques && encontrados < cantidad; i++) {
        if (fat[i] == FAT_LIBRE)
            bloques[encontrados++] = i;
    }

    if (encontrados != cantidad)
        return false;

    for (uint32_t i = 0; i < cantidad; i++) {
        fat[bloques[i]] = FAT_FIN;

        if (i > 0)
            fat[bloques[i - 1]] = bloques[i];
    }

    return true;
}

static char* bytes_a_hex(const void* datos, size_t cantidad) {
    const unsigned char* bytes = datos;
    char* resultado = malloc(cantidad * 2 + 1);

    if (resultado == NULL)
        return NULL;

    for (size_t i = 0; i < cantidad; i++)
        sprintf(resultado + i * 2, "%02X", bytes[i]);

    resultado[cantidad * 2] = '\0';
    return resultado;
}

static bool hex_a_bytes(const char* hex, void* datos, size_t cantidad) {
    unsigned char* bytes = datos;

    if (strlen(hex) != cantidad * 2)
        return false;

    for (size_t i = 0; i < cantidad; i++) {
        unsigned int valor;

        if (sscanf(hex + i * 2, "%2X", &valor) != 1)
            return false;

        bytes[i] = (unsigned char) valor;
    }

    return true;
}

static bool journal_fat(t_filesystem* fs, uint32_t asiento, uint32_t bloque, uint32_t valor) {
    char datos[64];
    snprintf(datos, sizeof(datos), "%08X|%08X", bloque, valor);
    return journal_agregar_modificacion(fs->journal, asiento, "OP_FAT", datos);
}

static bool journal_dir(t_filesystem* fs, uint32_t asiento, uint32_t indice, t_entrada_directorio* entrada) {
    char* nombre = bytes_a_hex(entrada->nombre, sizeof(entrada->nombre));

    if (nombre == NULL)
        return false;

    char* datos = NULL;
    int cantidad = asprintf(&datos, "%u|%u|%u|%08X|%s", indice, entrada->estado, entrada->tamanio, entrada->bloque_inicial, nombre);
    free(nombre);

    if (cantidad < 0 || datos == NULL)
        return false;

    bool ok = journal_agregar_modificacion(fs->journal, asiento, "OP_DIR", datos);
    free(datos);
    return ok;
}

static bool journal_write(t_filesystem* fs, uint32_t asiento, uint32_t bloque, const void* datos) {
    char* hex = bytes_a_hex(datos, fs->tam_bloque);

    if (hex == NULL)
        return false;

    char* informacion = NULL;
    int cantidad = asprintf(&informacion, "%08X|%s", bloque, hex);
    free(hex);

    if (cantidad < 0 || informacion == NULL)
        return false;

    bool ok = journal_agregar_modificacion(fs->journal, asiento, "OP_WRITE", informacion);
    free(informacion);
    return ok;
}

static bool aplicar_op_write(t_filesystem* fs, const char* datos) {
    char* copia = strdup(datos);

    if (copia == NULL)
        return false;

    char* separador = strchr(copia, '|');

    if (separador == NULL) {
        free(copia);
        return false;
    }

    *separador = '\0';
    uint32_t bloque = strtoul(copia, NULL, 16);
    char* buffer = malloc(fs->tam_bloque);

    if (buffer == NULL) {
        free(copia);
        return false;
    }

    bool ok = hex_a_bytes(separador + 1, buffer, fs->tam_bloque);

    if (ok) {
        ok = escribir_bloque(fs, bloque, buffer);
        if (ok)
            fsync(fs->fd);
    }

    free(buffer);
    free(copia);
    return ok;
}

static bool aplicar_op_fat(t_filesystem* fs, const char* datos) {
    char* copia = strdup(datos);

    if (copia == NULL)
        return false;

    char* separador = strchr(copia, '|');

    if (separador == NULL) {
        free(copia);
        return false;
    }

    *separador = '\0';
    uint32_t bloque = strtoul(copia, NULL, 16);
    uint32_t valor = strtoul(separador + 1, NULL, 16);

    if (bloque >= fs->cant_bloques) {
        free(copia);
        return false;
    }

    fs->fat[bloque] = valor;
    if (fs->logger != NULL)
        log_info(fs->logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", bloque, valor);
    bool ok = guardar_fat(fs);
    if (ok)
        fsync(fs->fd);
    free(copia);
    return ok;
}

static bool aplicar_op_dir(t_filesystem* fs, const char* datos) {
    char* copia = strdup(datos);

    if (copia == NULL)
        return false;

    char* campos[5];
    char* actual = copia;

    for (int i = 0; i < 5; i++) {
        campos[i] = actual;

        if (i < 4) {
            actual = strchr(actual, '|');

            if (actual == NULL) {
                free(copia);
                return false;
            }

            *actual = '\0';
            actual++;
        }
    }

    uint32_t indice = strtoul(campos[0], NULL, 10);

    if (indice >= cantidad_entradas(fs)) {
        free(copia);
        return false;
    }

    t_entrada_directorio* entrada = &fs->directorio[indice];
    entrada->estado = strtoul(campos[1], NULL, 10);
    entrada->tamanio = strtoul(campos[2], NULL, 10);
    entrada->bloque_inicial = strtoul(campos[3], NULL, 16);

    bool ok = hex_a_bytes(campos[4], entrada->nombre, sizeof(entrada->nombre));

    if (ok) {
        ok = guardar_directorio(fs);
        if (ok)
            fsync(fs->fd);
    }

    free(copia);
    return ok;
}

static bool recuperar_operacion(const char* tipo, const char* datos, void* contexto) {
    t_filesystem* fs = contexto;

    if (strcmp(tipo, "OP_WRITE") == 0)
        return aplicar_op_write(fs, datos);

    if (strcmp(tipo, "OP_FAT") == 0)
        return aplicar_op_fat(fs, datos);

    if (strcmp(tipo, "OP_DIR") == 0)
        return aplicar_op_dir(fs, datos);

    return false;
}

void filesystem_asignar_journal(t_filesystem* fs, t_journal* journal) {
    if (fs != NULL)
        fs->journal = journal;
}

bool filesystem_recuperar_journal(t_filesystem* fs) {
    if (fs == NULL || fs->journal == NULL)
        return true;

    return journal_recuperar(fs->journal, recuperar_operacion, fs);
}

t_filesystem* filesystem_inicializar(const char* path, uint32_t cant_bloques, uint32_t tam_bloque, uint32_t bloques_directorio, uint32_t retardo_acceso_bloque) {
    if (path == NULL || cant_bloques == 0 || tam_bloque == 0 || bloques_directorio == 0)
        return NULL;

    t_filesystem* fs = calloc(1, sizeof(t_filesystem));

    if (fs == NULL)
        return NULL;

    fs->fd = -1;
    fs->path = strdup(path);
    fs->cant_bloques = cant_bloques;
    fs->tam_bloque = tam_bloque;
    fs->bloques_directorio = bloques_directorio;
    fs->retardo_acceso_bloque = retardo_acceso_bloque;
    fs->bloque_inicio_fat = 1;
    fs->bloques_fat = calcular_bloques_fat(cant_bloques, tam_bloque);
    fs->bloque_inicio_directorio = fs->bloque_inicio_fat + fs->bloques_fat;
    fs->bloque_inicio_datos = fs->bloque_inicio_directorio + bloques_directorio;
    fs->ultimo_error = FILESYSTEM_ERROR_NINGUNO;

    if (fs->path == NULL || fs->bloque_inicio_datos >= cant_bloques ||
        pthread_mutex_init(&fs->mutex, NULL) != 0) {
        free(fs->path);
        free(fs);
        return NULL;
    }

    bool nuevo = access(path, F_OK) != 0;
    fs->fd = open(path, O_RDWR | O_CREAT, 0666);

    if (fs->fd == -1) {
        filesystem_destruir(fs);
        return NULL;
    }

    off_t tamanio = (off_t) cant_bloques * tam_bloque;

    if (nuevo) {
        if (ftruncate(fs->fd, tamanio) == -1 || !guardar_superbloque(fs) ||
            !inicializar_fat(fs) || !inicializar_directorio(fs) ||
            !filesystem_guardar_metadata(fs)) {
            filesystem_destruir(fs);
            return NULL;
        }

        return fs;
    }

    struct stat st;
    t_superbloque sb;

    if (fstat(fs->fd, &st) == -1 || st.st_size != tamanio ||
        !cargar_superbloque(fs, &sb) || !validar_superbloque(fs, &sb) ||
        !inicializar_fat(fs) || !cargar_fat(fs) || !cargar_directorio(fs)) {
        filesystem_destruir(fs);
        return NULL;
    }

    return fs;
}

void filesystem_destruir(t_filesystem* fs) {
    if (fs == NULL)
        return;

    if (fs->fd != -1)
        close(fs->fd);

    pthread_mutex_destroy(&fs->mutex);
    free(fs->path);
    free(fs->fat);
    free(fs->directorio);
    free(fs);
}

t_filesystem_error filesystem_obtener_ultimo_error(t_filesystem* fs) {
    if (fs == NULL)
        return FILESYSTEM_ERROR_OTRO;

    return fs->ultimo_error;
}

bool filesystem_guardar_checkpoint(t_filesystem* fs, const char* nombre, const void* contenido, uint32_t tamanio) {
    if (fs == NULL || nombre == NULL || fs->journal == NULL ||
        (tamanio > 0 && contenido == NULL) || strlen(nombre) >= 23)
        return false;

    pthread_mutex_lock(&fs->mutex);
    fs->ultimo_error = FILESYSTEM_ERROR_NINGUNO;

    int indice = buscar_entrada(fs, nombre);
    bool existe = indice >= 0;

    if (!existe)
        indice = buscar_entrada_libre(fs);

    if (indice < 0) {
        fs->ultimo_error = FILESYSTEM_ERROR_DIRECTORIO;
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    uint32_t* fat_nueva = malloc(fs->cant_bloques * sizeof(uint32_t));

    if (fat_nueva == NULL) {
        fs->ultimo_error = FILESYSTEM_ERROR_OTRO;
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    memcpy(fat_nueva, fs->fat, fs->cant_bloques * sizeof(uint32_t));

    if (existe)
        liberar_cadena(fat_nueva, fs->cant_bloques, fs->directorio[indice].bloque_inicial, fs->bloque_inicio_datos);

    uint32_t cantidad = tamanio == 0 ? 0 : (tamanio + fs->tam_bloque - 1) / fs->tam_bloque;
    uint32_t* bloques = cantidad > 0 ? malloc(cantidad * sizeof(uint32_t)) : NULL;

    if (cantidad > 0 && (bloques == NULL || !reservar_bloques(fs, fat_nueva, cantidad, bloques))) {
        free(bloques);
        free(fat_nueva);
        fs->ultimo_error = FILESYSTEM_ERROR_FAT;
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    t_entrada_directorio entrada = {0};
    entrada.estado = ESTADO_OCUPADO;
    strncpy(entrada.nombre, nombre, sizeof(entrada.nombre) - 1);
    entrada.tamanio = tamanio;
    entrada.bloque_inicial = cantidad > 0 ? bloques[0] : 0;

    uint32_t asiento;

    if (!journal_iniciar_asiento(fs->journal, &asiento)) {
        free(bloques);
        free(fat_nueva);
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    for (uint32_t i = 0; i < fs->cant_bloques; i++) {
        if (fat_nueva[i] != fs->fat[i] && !journal_fat(fs, asiento, i, fat_nueva[i])) {
            free(bloques);
            free(fat_nueva);
            pthread_mutex_unlock(&fs->mutex);
            return false;
        }
    }

    if (!journal_dir(fs, asiento, indice, &entrada)) {
        free(bloques);
        free(fat_nueva);
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    char* buffer = calloc(1, fs->tam_bloque);

    if (cantidad > 0 && buffer == NULL) {
        free(bloques);
        free(fat_nueva);
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    for (uint32_t i = 0; i < cantidad; i++) {
        memset(buffer, 0, fs->tam_bloque);
        uint32_t offset = i * fs->tam_bloque;
        uint32_t copiar = tamanio - offset;

        if (copiar > fs->tam_bloque)
            copiar = fs->tam_bloque;

        memcpy(buffer, (const char*) contenido + offset, copiar);

        if (!journal_write(fs, asiento, bloques[i], buffer)) {
            free(buffer);
            free(bloques);
            free(fat_nueva);
            pthread_mutex_unlock(&fs->mutex);
            return false;
        }
    }

    free(buffer);

    if (!journal_commit(fs->journal, asiento)) {
        free(bloques);
        free(fat_nueva);
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    for (uint32_t i = 0; i < fs->cant_bloques; i++) {
        if (fat_nueva[i] != fs->fat[i] && fs->logger != NULL)
            log_info(fs->logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", i, fat_nueva[i]);
    }

    memcpy(fs->fat, fat_nueva, fs->cant_bloques * sizeof(uint32_t));
    memcpy(&fs->directorio[indice], &entrada, sizeof(t_entrada_directorio));
    free(fat_nueva);

    for (uint32_t i = 0; i < cantidad; i++) {
        char* bloque = calloc(1, fs->tam_bloque);

        if (bloque == NULL) {
            free(bloques);
            pthread_mutex_unlock(&fs->mutex);
            return false;
        }

        uint32_t offset = i * fs->tam_bloque;
        uint32_t copiar = tamanio - offset;

        if (copiar > fs->tam_bloque)
            copiar = fs->tam_bloque;

        memcpy(bloque, (const char*) contenido + offset, copiar);
        if (fs->logger != NULL)
            log_info(fs->logger, "## Acceso Bloque - Checkpoint: %s - Bloque: %u", nombre, bloques[i]);
        bool ok = escribir_bloque(fs, bloques[i], bloque);
        free(bloque);

        if (!ok) {
            free(bloques);
            pthread_mutex_unlock(&fs->mutex);
            return false;
        }
    }

    free(bloques);

    if (!filesystem_guardar_metadata(fs)) {
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    bool ok = journal_applied(fs->journal, asiento);
    pthread_mutex_unlock(&fs->mutex);
    return ok;
}

bool filesystem_cargar_checkpoint(t_filesystem* fs, const char* nombre, void** contenido, uint32_t* tamanio) {
    if (fs == NULL || nombre == NULL || contenido == NULL || tamanio == NULL)
        return false;

    pthread_mutex_lock(&fs->mutex);
    int indice = buscar_entrada(fs, nombre);

    if (indice < 0) {
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    t_entrada_directorio* entrada = &fs->directorio[indice];
    *tamanio = entrada->tamanio;

    if (*tamanio == 0) {
        *contenido = NULL;
        pthread_mutex_unlock(&fs->mutex);
        return true;
    }

    char* resultado = malloc(*tamanio);
    char* bloque = malloc(fs->tam_bloque);

    if (resultado == NULL || bloque == NULL) {
        free(resultado);
        free(bloque);
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    uint32_t restante = *tamanio;
    uint32_t actual = entrada->bloque_inicial;
    uint32_t offset = 0;

    while (restante > 0) {
        if (actual < fs->bloque_inicio_datos || actual >= fs->cant_bloques) {
            free(resultado);
            free(bloque);
            pthread_mutex_unlock(&fs->mutex);
            return false;
        }

        if (fs->logger != NULL)
            log_info(fs->logger, "## Acceso Bloque - Checkpoint: %s - Bloque: %u", nombre, actual);

        if (!leer_bloque(fs, actual, bloque)) {
            free(resultado);
            free(bloque);
            pthread_mutex_unlock(&fs->mutex);
            return false;
        }

        uint32_t copiar = restante > fs->tam_bloque ? fs->tam_bloque : restante;
        memcpy(resultado + offset, bloque, copiar);
        offset += copiar;
        restante -= copiar;

        uint32_t siguiente = fs->fat[actual];
        if (fs->logger != NULL)
            log_info(fs->logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", actual, siguiente);

        if (restante == 0)
            break;

        actual = siguiente;

        if (actual == FAT_FIN || actual == FAT_LIBRE ||
            actual == FAT_RESERVADO || actual >= fs->cant_bloques) {
            free(resultado);
            free(bloque);
            pthread_mutex_unlock(&fs->mutex);
            return false;
        }
    }

    free(bloque);
    *contenido = resultado;
    pthread_mutex_unlock(&fs->mutex);
    return true;
}

bool filesystem_eliminar_checkpoint(t_filesystem* fs, const char* nombre) {
    if (fs == NULL || nombre == NULL || fs->journal == NULL)
        return false;

    pthread_mutex_lock(&fs->mutex);
    fs->ultimo_error = FILESYSTEM_ERROR_NINGUNO;

    int indice = buscar_entrada(fs, nombre);

    if (indice < 0) {
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    uint32_t* fat_nueva = malloc(fs->cant_bloques * sizeof(uint32_t));

    if (fat_nueva == NULL) {
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    memcpy(fat_nueva, fs->fat, fs->cant_bloques * sizeof(uint32_t));
    liberar_cadena(fat_nueva, fs->cant_bloques, fs->directorio[indice].bloque_inicial, fs->bloque_inicio_datos);

    t_entrada_directorio entrada = {0};
    uint32_t asiento;

    if (!journal_iniciar_asiento(fs->journal, &asiento)) {
        free(fat_nueva);
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    for (uint32_t i = 0; i < fs->cant_bloques; i++) {
        if (fat_nueva[i] != fs->fat[i] && !journal_fat(fs, asiento, i, fat_nueva[i])) {
            free(fat_nueva);
            pthread_mutex_unlock(&fs->mutex);
            return false;
        }
    }

    if (!journal_dir(fs, asiento, indice, &entrada) || !journal_commit(fs->journal, asiento)) {
        free(fat_nueva);
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    for (uint32_t i = 0; i < fs->cant_bloques; i++) {
        if (fat_nueva[i] != fs->fat[i] && fs->logger != NULL)
            log_info(fs->logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", i, fat_nueva[i]);
    }

    memcpy(fs->fat, fat_nueva, fs->cant_bloques * sizeof(uint32_t));
    memcpy(&fs->directorio[indice], &entrada, sizeof(t_entrada_directorio));
    free(fat_nueva);

    if (!filesystem_guardar_metadata(fs)) {
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }

    bool ok = journal_applied(fs->journal, asiento);
    pthread_mutex_unlock(&fs->mutex);
    return ok;
}

bool filesystem_obtener_tamanio_checkpoint(t_filesystem* fs, const char* nombre, uint32_t* tamanio) {
    if (fs == NULL || nombre == NULL || tamanio == NULL)
        return false;

    pthread_mutex_lock(&fs->mutex);
    int indice = buscar_entrada(fs, nombre);
    if (indice < 0) {
        pthread_mutex_unlock(&fs->mutex);
        return false;
    }
    *tamanio = fs->directorio[indice].tamanio;
    pthread_mutex_unlock(&fs->mutex);
    return true;
}

bool filesystem_obtener_superbloque(t_filesystem* fs, t_superbloque* superbloque) {
    if (fs == NULL || superbloque == NULL)
        return false;

    pthread_mutex_lock(&fs->mutex);
    bool ok = cargar_superbloque(fs, superbloque);
    pthread_mutex_unlock(&fs->mutex);
    return ok;
}

void filesystem_listar_directorio(t_filesystem* fs) {
    if (fs == NULL)
        return;

    pthread_mutex_lock(&fs->mutex);

    printf("\n%-5s %-8s %-23s %-10s %-15s\n", "IND", "ESTADO", "NOMBRE", "TAMANIO", "BLOQUE");
    printf("-----------------------------------------------------------------\n");

    for (uint32_t i = 0; i < cantidad_entradas(fs); i++) {
        t_entrada_directorio* entrada = &fs->directorio[i];

        if (entrada->estado == ESTADO_OCUPADO)
            printf("%-5u %-8s %-23s %-10u %-15u\n", i, "OCUPADO", entrada->nombre, entrada->tamanio, entrada->bloque_inicial);
    }

    printf("\n");
    pthread_mutex_unlock(&fs->mutex);
}

bool filesystem_cat(t_filesystem* fs, const char* nombre, uint32_t cantidad) {
    if (fs == NULL || nombre == NULL)
        return false;

    void* contenido = NULL;
    uint32_t tamanio = 0;

    if (!filesystem_cargar_checkpoint(fs, nombre, &contenido, &tamanio))
        return false;

    uint32_t mostrar = cantidad;

    if (mostrar > tamanio)
        mostrar = tamanio;

    printf("\n");

    for (uint32_t i = 0; i < mostrar; i++)
        printf("%02X ", ((unsigned char*) contenido)[i]);

    printf("\n\n");
    free(contenido);
    return true;
}

void filesystem_asignar_logger(t_filesystem* fs, t_log* logger) {
    if (fs != NULL)
        fs->logger = logger;
}

void filesystem_info(t_filesystem* fs) {
    if (fs == NULL)
        return;

    pthread_mutex_lock(&fs->mutex);

    printf("\n========== STORAGE INFO ==========\n");
    printf("Formato: FAT32_TRAIN\n");
    printf("Archivo: %s\n", fs->path);
    printf("Cantidad de bloques: %u\n", fs->cant_bloques);
    printf("Tamaño de bloque: %u bytes\n", fs->tam_bloque);
    printf("Tamaño total: %llu bytes\n", (unsigned long long) fs->cant_bloques * fs->tam_bloque);
    printf("Bloques de FAT: %u\n", fs->bloques_fat);
    printf("Bloques de directorio: %u\n", fs->bloques_directorio);
    printf("Primer bloque de FAT: %u\n", fs->bloque_inicio_fat);
    printf("Primer bloque de directorio: %u\n", fs->bloque_inicio_directorio);
    printf("Primer bloque de datos: %u\n", fs->bloque_inicio_datos);
    printf("Bloques disponibles para datos: %u\n", fs->cant_bloques - fs->bloque_inicio_datos);
    printf("Entradas del directorio: %u\n", cantidad_entradas(fs));
    printf("==================================\n\n");

    pthread_mutex_unlock(&fs->mutex);
}

void filesystem_ls(t_filesystem* fs) {
    filesystem_listar_directorio(fs);
}

