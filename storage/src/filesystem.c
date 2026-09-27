#include "filesystem.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>


static uint32_t calcular_bloques_fat(uint32_t cant_bloques, uint32_t tam_bloque) {
    uint64_t bytes_fat = (uint64_t)cant_bloques * sizeof(t_fat_entry);

    return (bytes_fat + tam_bloque - 1) / tam_bloque;
}


static bool calcular_layout(t_filesystem* filesystem) {
    filesystem->bloques_fat = calcular_bloques_fat(
        filesystem->superbloque.cant_bloques,
        filesystem->superbloque.tam_bloque
    );

    filesystem->bloque_inicio_directorio = 1 + filesystem->bloques_fat;

    filesystem->bloque_inicio_datos =
        filesystem->bloque_inicio_directorio +
        filesystem->superbloque.bloques_directorio;

    if (filesystem->bloque_inicio_datos >= filesystem->superbloque.cant_bloques)
        return false;

    return true;
}


static bool crear_volumen(t_filesystem* filesystem) {
    uint64_t tamanio_total =
        (uint64_t)filesystem->superbloque.cant_bloques *
        filesystem->superbloque.tam_bloque;

    if (ftruncate(filesystem->fd, tamanio_total) == -1) {
        perror("ftruncate");
        return false;
    }

    return true;
}


static bool inicializar_superbloque(t_filesystem* filesystem, uint32_t cant_bloques, uint32_t tam_bloque, uint32_t bloques_directorio) {
    memset(&filesystem->superbloque, 0, sizeof(t_superbloque));

    memcpy(
        filesystem->superbloque.firma,
        FIRMA_FILESYSTEM,
        sizeof(filesystem->superbloque.firma)
    );

    filesystem->superbloque.cant_bloques = cant_bloques;
    filesystem->superbloque.tam_bloque = tam_bloque;
    filesystem->superbloque.bloques_directorio = bloques_directorio;

    return true;
}


static bool inicializar_fat(t_filesystem* filesystem) {
    uint32_t cant_bloques = filesystem->superbloque.cant_bloques;

    filesystem->fat = calloc(cant_bloques, sizeof(t_fat_entry));

    if (filesystem->fat == NULL)
        return false;

    for (uint32_t i = 0; i < filesystem->bloque_inicio_datos; i++)
        filesystem->fat[i] = FAT_FIN;

    return true;
}


static bool inicializar_directorio(t_filesystem* filesystem) {
    uint32_t tamanio_entrada = sizeof(t_entrada_directorio);

    uint64_t tamanio_directorio =
        (uint64_t)filesystem->superbloque.bloques_directorio *
        filesystem->superbloque.tam_bloque;

    filesystem->cantidad_entradas_directorio =
        tamanio_directorio / tamanio_entrada;

    if (filesystem->cantidad_entradas_directorio == 0)
        return false;

    filesystem->directorio = calloc(
        filesystem->cantidad_entradas_directorio,
        sizeof(t_entrada_directorio)
    );

    if (filesystem->directorio == NULL)
        return false;

    return true;
}


static bool escribir_superbloque(t_filesystem* filesystem) {
    void* bloque = calloc(1, filesystem->superbloque.tam_bloque);

    if (bloque == NULL)
        return false;

    memcpy(
        bloque,
        &filesystem->superbloque,
        sizeof(t_superbloque)
    );

    bool resultado = filesystem_escribir_bloque(filesystem, 0, bloque);

    free(bloque);

    return resultado;
}


static bool escribir_fat(t_filesystem* filesystem) {
    uint32_t tam_bloque = filesystem->superbloque.tam_bloque;

    uint64_t bytes_fat =
        (uint64_t)filesystem->superbloque.cant_bloques *
        sizeof(t_fat_entry);

    uint64_t tamanio_buffer =
        (uint64_t)filesystem->bloques_fat *
        tam_bloque;

    char* buffer = calloc(1, tamanio_buffer);

    if (buffer == NULL)
        return false;

    memcpy(buffer, filesystem->fat, bytes_fat);

    bool resultado = true;

    for (uint32_t i = 0; i < filesystem->bloques_fat; i++) {
        if (!filesystem_escribir_bloque(
                filesystem,
                1 + i,
                buffer + (i * tam_bloque))) {

            resultado = false;
            break;
        }
    }

    free(buffer);

    return resultado;
}


static bool escribir_directorio(t_filesystem* filesystem) {
    uint32_t tam_bloque = filesystem->superbloque.tam_bloque;

    uint64_t tamanio_directorio =
        (uint64_t)filesystem->superbloque.bloques_directorio *
        tam_bloque;

    char* buffer = calloc(1, tamanio_directorio);

    if (buffer == NULL)
        return false;

    memcpy(
        buffer,
        filesystem->directorio,
        filesystem->cantidad_entradas_directorio * sizeof(t_entrada_directorio)
    );

    bool resultado = true;

    for (uint32_t i = 0; i < filesystem->superbloque.bloques_directorio; i++) {
        if (!filesystem_escribir_bloque(
                filesystem,
                filesystem->bloque_inicio_directorio + i,
                buffer + (i * tam_bloque))) {

            resultado = false;
            break;
        }
    }

    free(buffer);

    return resultado;
}


static bool cargar_superbloque(t_filesystem* filesystem) {
    printf("DEBUG SB: fd=%d\n", filesystem->fd);
    printf("DEBUG SB: tam_bloque=%u\n", filesystem->superbloque.tam_bloque);

    void* bloque = calloc(1, filesystem->superbloque.tam_bloque);

    if (bloque == NULL) {
        printf("DEBUG SB: calloc fallo\n");
        return false;
    }

    off_t offset = 0;

    ssize_t bytes = pread(filesystem->fd, bloque, filesystem->superbloque.tam_bloque, offset);

    printf("DEBUG SB: pread devolvio %ld bytes\n", bytes);

    if (bytes != filesystem->superbloque.tam_bloque) {
        perror("DEBUG SB: pread");
        free(bloque);
        return false;
    }

    memcpy(&filesystem->superbloque, bloque, sizeof(t_superbloque));

    printf("DEBUG SB: firma='%.*s'\n", 11, filesystem->superbloque.firma);
    printf("DEBUG SB: tam=%u\n", filesystem->superbloque.tam_bloque);
    printf("DEBUG SB: cant=%u\n", filesystem->superbloque.cant_bloques);
    printf("DEBUG SB: dir=%u\n", filesystem->superbloque.bloques_directorio);

    free(bloque);

    return true;
}


static bool validar_superbloque(t_filesystem* filesystem, uint32_t cant_bloques, uint32_t tam_bloque, uint32_t bloques_directorio) {
    if (memcmp(
            filesystem->superbloque.firma,
            FIRMA_FILESYSTEM,
            strlen(FIRMA_FILESYSTEM)
        ) != 0) {

        return false;
    }

    if (filesystem->superbloque.cant_bloques != cant_bloques)
        return false;

    if (filesystem->superbloque.tam_bloque != tam_bloque)
        return false;

    if (filesystem->superbloque.bloques_directorio != bloques_directorio)
        return false;

    return true;
}


static bool cargar_fat(t_filesystem* filesystem) {
    uint32_t tam_bloque = filesystem->superbloque.tam_bloque;

    uint64_t bytes_fat =
        (uint64_t)filesystem->superbloque.cant_bloques *
        sizeof(t_fat_entry);

    uint64_t tamanio_buffer =
        (uint64_t)filesystem->bloques_fat *
        tam_bloque;

    char* buffer = calloc(1, tamanio_buffer);

    if (buffer == NULL)
        return false;

    filesystem->fat = calloc(
        filesystem->superbloque.cant_bloques,
        sizeof(t_fat_entry)
    );

    if (filesystem->fat == NULL) {
        free(buffer);
        return false;
    }

    bool resultado = true;

    for (uint32_t i = 0; i < filesystem->bloques_fat; i++) {
        if (!filesystem_leer_bloque(
                filesystem,
                1 + i,
                buffer + (i * tam_bloque))) {

            resultado = false;
            break;
        }
    }

    if (resultado)
        memcpy(filesystem->fat, buffer, bytes_fat);

    free(buffer);

    if (!resultado) {
        free(filesystem->fat);
        filesystem->fat = NULL;
    }

    return resultado;
}


static bool cargar_directorio(t_filesystem* filesystem) {
    uint32_t tam_bloque = filesystem->superbloque.tam_bloque;

    uint64_t tamanio_directorio =
        (uint64_t)filesystem->superbloque.bloques_directorio *
        tam_bloque;

    filesystem->cantidad_entradas_directorio =
        tamanio_directorio / sizeof(t_entrada_directorio);

    if (filesystem->cantidad_entradas_directorio == 0)
        return false;

    char* buffer = calloc(1, tamanio_directorio);

    if (buffer == NULL)
        return false;

    filesystem->directorio = calloc(
        filesystem->cantidad_entradas_directorio,
        sizeof(t_entrada_directorio)
    );

    if (filesystem->directorio == NULL) {
        free(buffer);
        return false;
    }

    bool resultado = true;

    for (uint32_t i = 0; i < filesystem->superbloque.bloques_directorio; i++) {
        if (!filesystem_leer_bloque(
                filesystem,
                filesystem->bloque_inicio_directorio + i,
                buffer + (i * tam_bloque))) {

            resultado = false;
            break;
        }
    }

    if (resultado) {
        memcpy(
            filesystem->directorio,
            buffer,
            filesystem->cantidad_entradas_directorio * sizeof(t_entrada_directorio)
        );
    }

    free(buffer);

    if (!resultado) {
        free(filesystem->directorio);
        filesystem->directorio = NULL;
    }

    return resultado;
}


static bool cargar_filesystem_existente(t_filesystem* filesystem, uint32_t cant_bloques, uint32_t tam_bloque, uint32_t bloques_directorio) {
    printf("DEBUG: cargando filesystem existente\n");

    filesystem->superbloque.tam_bloque = tam_bloque;

    printf("DEBUG: intentando cargar superbloque\n");

    if (!cargar_superbloque(filesystem)) {
        printf("DEBUG: fallo al cargar superbloque\n");
        return false;
    }

    printf("DEBUG: superbloque cargado\n");
    printf("DEBUG: firma='%s'\n", filesystem->superbloque.firma);
    printf("DEBUG: cant_bloques=%u\n", filesystem->superbloque.cant_bloques);
    printf("DEBUG: tam_bloque=%u\n", filesystem->superbloque.tam_bloque);
    printf("DEBUG: bloques_directorio=%u\n", filesystem->superbloque.bloques_directorio);

    if (!validar_superbloque(filesystem, cant_bloques, tam_bloque, bloques_directorio)) {
        printf("DEBUG: superbloque invalido\n");
        return false;
    }

    printf("DEBUG: superbloque valido\n");

    if (!calcular_layout(filesystem)) {
        printf("DEBUG: fallo al calcular layout\n");
        return false;
    }

    printf("DEBUG: layout calculado\n");

    if (!cargar_fat(filesystem)) {
        printf("DEBUG: fallo al cargar FAT\n");
        return false;
    }

    printf("DEBUG: FAT cargada\n");

    if (!cargar_directorio(filesystem)) {
        printf("DEBUG: fallo al cargar directorio\n");
        return false;
    }

    printf("DEBUG: directorio cargado\n");

    return true;
}


static bool crear_filesystem_nuevo(t_filesystem* filesystem, uint32_t cant_bloques, uint32_t tam_bloque, uint32_t bloques_directorio) {
    if (!inicializar_superbloque(
            filesystem,
            cant_bloques,
            tam_bloque,
            bloques_directorio)) {

        return false;
    }

    if (!calcular_layout(filesystem))
        return false;

    if (!crear_volumen(filesystem))
        return false;

    if (!inicializar_fat(filesystem))
        return false;

    if (!inicializar_directorio(filesystem))
        return false;

    if (!filesystem_guardar_metadata(filesystem))
        return false;

    return true;
}


bool filesystem_guardar_metadata(t_filesystem* filesystem) {
    if (filesystem == NULL)
        return false;

    if (!escribir_superbloque(filesystem))
        return false;

    if (!escribir_fat(filesystem))
        return false;

    if (!escribir_directorio(filesystem))
        return false;

    return true;
}


t_filesystem* filesystem_inicializar(const char* path, uint32_t cant_bloques, uint32_t tam_bloque, uint32_t bloques_directorio) {
    if (path == NULL)
        return NULL;

    if (cant_bloques == 0 || tam_bloque == 0 || bloques_directorio == 0)
        return NULL;

    t_filesystem* filesystem = calloc(1, sizeof(t_filesystem));

    if (filesystem == NULL)
        return NULL;

    filesystem->fd = -1;

    struct stat estado;

    if (stat(path, &estado) == 0 && estado.st_size > 0) {
        filesystem->fd = open(path, O_RDWR);

        if (filesystem->fd == -1) {
            free(filesystem);
            return NULL;
        }

        if (!cargar_filesystem_existente(
                filesystem,
                cant_bloques,
                tam_bloque,
                bloques_directorio)) {

            free(filesystem->fat);
            free(filesystem->directorio);
            close(filesystem->fd);
            free(filesystem);

            return NULL;
        }

        return filesystem;
    }

    filesystem->fd = open(path, O_RDWR | O_CREAT, 0666);

    if (filesystem->fd == -1) {
        perror("open storage.dat");
        free(filesystem);
        return NULL;
    }

    if (!crear_filesystem_nuevo(
            filesystem,
            cant_bloques,
            tam_bloque,
            bloques_directorio)) {

        filesystem_destruir(filesystem);
        return NULL;
    }

    return filesystem;
}


void filesystem_destruir(t_filesystem* filesystem) {
    if (filesystem == NULL)
        return;

    filesystem_sync(filesystem);

    free(filesystem->fat);
    free(filesystem->directorio);

    if (filesystem->fd != -1)
        close(filesystem->fd);

    free(filesystem);
}


bool filesystem_leer_bloque(t_filesystem* filesystem, uint32_t numero_bloque, void* buffer) {
    if (filesystem == NULL || buffer == NULL)
        return false;

    if (filesystem->fd == -1)
        return false;

    if (numero_bloque >= filesystem->superbloque.cant_bloques)
        return false;

    off_t offset =
        (off_t)numero_bloque *
        filesystem->superbloque.tam_bloque;

    ssize_t bytes = pread(
        filesystem->fd,
        buffer,
        filesystem->superbloque.tam_bloque,
        offset
    );

    return bytes == filesystem->superbloque.tam_bloque;
}


bool filesystem_escribir_bloque(t_filesystem* filesystem, uint32_t numero_bloque, const void* buffer) {
    if (filesystem == NULL || buffer == NULL)
        return false;

    if (filesystem->fd == -1)
        return false;

    if (numero_bloque >= filesystem->superbloque.cant_bloques)
        return false;

    off_t offset =
        (off_t)numero_bloque *
        filesystem->superbloque.tam_bloque;

    ssize_t bytes = pwrite(
        filesystem->fd,
        buffer,
        filesystem->superbloque.tam_bloque,
        offset
    );

    return bytes == filesystem->superbloque.tam_bloque;
}


int filesystem_buscar_archivo(t_filesystem* filesystem, const char* nombre) {
    if (filesystem == NULL || nombre == NULL)
        return -1;

    for (uint32_t i = 0; i < filesystem->cantidad_entradas_directorio; i++) {
        if (filesystem->directorio[i].estado == 0)
            continue;

        if (strncmp(filesystem->directorio[i].nombre, nombre, sizeof(filesystem->directorio[i].nombre)) == 0)
            return (int)i;
    }

    return -1;
}

int filesystem_buscar_bloque_libre(t_filesystem* filesystem) {
    if (filesystem == NULL || filesystem->fat == NULL)
        return -1;

    for (uint32_t i = filesystem->bloque_inicio_datos; i < filesystem->superbloque.cant_bloques; i++) {
        if (filesystem->fat[i] == FAT_LIBRE)
            return i;
    }

    return -1;
}


bool filesystem_sync(t_filesystem* filesystem) {
    if (filesystem == NULL || filesystem->fd == -1)
        return false;

    return fsync(filesystem->fd) == 0;
}