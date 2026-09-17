#ifndef FILESYSTEM_H
#define FILESYSTEM_H

#include <stdint.h>
#include <stdbool.h>

#define FIRMA_FILESYSTEM "FAT32-T"

#define FAT_LIBRE 0x00000000
#define FAT_FIN   0xFFFFFFFF

typedef struct {
    char firma[8];
    uint32_t tam_bloque;
    uint32_t cant_bloques;
    uint32_t bloques_directorio;
} t_superbloque;

typedef uint32_t t_fat_entry;

typedef struct {
    char nombre[256];
    uint32_t bloque_inicial;
    uint32_t tamanio;
    bool ocupado;
} t_entrada_directorio;

typedef struct {
    t_superbloque superbloque;

    t_fat_entry* fat;
    t_entrada_directorio* directorio;

    uint32_t bloques_fat;
    uint32_t cantidad_entradas_directorio;
    uint32_t bloque_inicio_directorio;
    uint32_t bloque_inicio_datos;

    int fd;
} t_filesystem;


/* Inicialización y finalización */

t_filesystem* filesystem_inicializar(
    const char* path,
    uint32_t cant_bloques,
    uint32_t tam_bloque,
    uint32_t bloques_directorio
);

void filesystem_destruir(t_filesystem* filesystem);


/* Acceso al volumen */

bool filesystem_leer_bloque(
    t_filesystem* filesystem,
    uint32_t numero_bloque,
    void* buffer
);

bool filesystem_escribir_bloque(
    t_filesystem* filesystem,
    uint32_t numero_bloque,
    const void* buffer
);


/* Directorio */

int filesystem_buscar_archivo(
    t_filesystem* filesystem,
    const char* nombre
);


/* FAT */

int filesystem_buscar_bloque_libre(
    t_filesystem* filesystem
);


/* Persistencia */

bool filesystem_guardar_metadata(
    t_filesystem* filesystem
);

bool filesystem_sync(
    t_filesystem* filesystem
);

#endif