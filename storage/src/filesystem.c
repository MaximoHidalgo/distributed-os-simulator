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


static bool crear_volumen(t_filesystem* filesystem) {
    uint64_t tamanio_total = (uint64_t)filesystem->superbloque.cant_bloques * filesystem->superbloque.tam_bloque;

    if (ftruncate(filesystem->fd, tamanio_total) == -1) {
        perror("ftruncate");
        return false;
    }

    return true;
}


static bool inicializar_superbloque(t_filesystem* filesystem) {
    memset(&filesystem->superbloque, 0, sizeof(t_superbloque));

    memcpy(filesystem->superbloque.firma, FIRMA_FILESYSTEM, sizeof(filesystem->superbloque.firma));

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
    uint64_t tamanio_directorio = (uint64_t)filesystem->superbloque.bloques_directorio * filesystem->superbloque.tam_bloque;

    filesystem->cantidad_entradas_directorio = tamanio_directorio / tamanio_entrada;

    filesystem->directorio = calloc(filesystem->cantidad_entradas_directorio, sizeof(t_entrada_directorio));

    if (filesystem->directorio == NULL)
        return false;

    return true;
}


static bool escribir_superbloque(t_filesystem* filesystem) {
    void* bloque = calloc(1, filesystem->superbloque.tam_bloque);

    if (bloque == NULL)
        return false;

    memcpy(bloque, &filesystem->superbloque, sizeof(t_superbloque));

    bool resultado = filesystem_escribir_bloque(filesystem, 0, bloque);

    free(bloque);

    return resultado;
}


static bool escribir_fat(t_filesystem* filesystem) {
    uint32_t tam_bloque = filesystem->superbloque.tam_bloque;
    uint64_t bytes_fat = (uint64_t)filesystem->superbloque.cant_bloques * sizeof(t_fat_entry);

    char* buffer = calloc(filesystem->bloques_fat, tam_bloque);

    if (buffer == NULL)
        return false;

    memcpy(buffer, filesystem->fat, bytes_fat);

    bool resultado = true;

    for (uint32_t i = 0; i < filesystem->bloques_fat; i++) {
        if (!filesystem_escribir_bloque(filesystem, 1 + i, buffer + (i * tam_bloque))) {
            resultado = false;
            break;
        }
    }

    free(buffer);

    return resultado;
}


static bool escribir_directorio(t_filesystem* filesystem) {
    uint32_t tam_bloque = filesystem->superbloque.tam_bloque;
    uint64_t tamanio_directorio = (uint64_t)filesystem->superbloque.bloques_directorio * tam_bloque;

    char* buffer = calloc(1, tamanio_directorio);

    if (buffer == NULL)
        return false;

    memcpy(buffer, filesystem->directorio, filesystem->cantidad_entradas_directorio * sizeof(t_entrada_directorio));

    bool resultado = true;

    for (uint32_t i = 0; i < filesystem->superbloque.bloques_directorio; i++) {
        if (!filesystem_escribir_bloque(filesystem, filesystem->bloque_inicio_directorio + i, buffer + (i * tam_bloque))) {
            resultado = false;
            break;
        }
    }

    free(buffer);

    return resultado;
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

    t_filesystem* filesystem = calloc(1, sizeof(t_filesystem));

    if (filesystem == NULL)
        return NULL;

    /*
     * Primero se inicializa la estructura del superbloque.
     * Luego se cargan los valores provenientes de la configuracion.
     */
    if (!inicializar_superbloque(filesystem)) {
        free(filesystem);
        return NULL;
    }

    filesystem->superbloque.cant_bloques = cant_bloques;
    filesystem->superbloque.tam_bloque = tam_bloque;
    filesystem->superbloque.bloques_directorio = bloques_directorio;

    filesystem->bloques_fat = calcular_bloques_fat(cant_bloques, tam_bloque);

    filesystem->bloque_inicio_directorio = 1 + filesystem->bloques_fat;

    filesystem->bloque_inicio_datos = filesystem->bloque_inicio_directorio + bloques_directorio;

    filesystem->fd = open(path, O_RDWR | O_CREAT, 0666);

    if (filesystem->fd == -1) {
        perror("open storage.dat");
        free(filesystem);
        return NULL;
    }

    if (!crear_volumen(filesystem)) {
        close(filesystem->fd);
        free(filesystem);
        return NULL;
    }

    if (!inicializar_fat(filesystem)) {
        close(filesystem->fd);
        free(filesystem);
        return NULL;
    }

    if (!inicializar_directorio(filesystem)) {
        free(filesystem->fat);
        close(filesystem->fd);
        free(filesystem);
        return NULL;
    }

    if (!filesystem_guardar_metadata(filesystem)) {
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

    if (numero_bloque >= filesystem->superbloque.cant_bloques)
        return false;

    off_t offset = (off_t)numero_bloque * filesystem->superbloque.tam_bloque;

    ssize_t bytes = pread(filesystem->fd, buffer, filesystem->superbloque.tam_bloque, offset);

    return bytes == filesystem->superbloque.tam_bloque;
}


bool filesystem_escribir_bloque(t_filesystem* filesystem, uint32_t numero_bloque, const void* buffer) {
    if (filesystem == NULL || buffer == NULL)
        return false;

    if (numero_bloque >= filesystem->superbloque.cant_bloques)
        return false;

    off_t offset = (off_t)numero_bloque * filesystem->superbloque.tam_bloque;

    ssize_t bytes = pwrite(filesystem->fd, buffer, filesystem->superbloque.tam_bloque, offset);

    return bytes == filesystem->superbloque.tam_bloque;
}


int filesystem_buscar_archivo(t_filesystem* filesystem, const char* nombre) {
    if (filesystem == NULL || nombre == NULL)
        return -1;

    for (uint32_t i = 0; i < filesystem->cantidad_entradas_directorio; i++) {
        if (!filesystem->directorio[i].ocupado)
            continue;

        if (strcmp(filesystem->directorio[i].nombre, nombre) == 0)
            return i;
    }

    return -1;
}


int filesystem_buscar_bloque_libre(t_filesystem* filesystem) {
    if (filesystem == NULL)
        return -1;

    for (uint32_t i = filesystem->bloque_inicio_datos; i < filesystem->superbloque.cant_bloques; i++) {
        if (filesystem->fat[i] == FAT_LIBRE)
            return i;
    }

    return -1;
}


bool filesystem_sync(t_filesystem* filesystem) {
    if (filesystem == NULL)
        return false;

    return fsync(filesystem->fd) == 0;
}