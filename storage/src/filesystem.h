#ifndef FILESYSTEM_H_
#define FILESYSTEM_H_

#include <stdbool.h>
#include <stdint.h>

typedef struct __attribute__((packed)) {
    char firma[11];
    uint32_t tam_bloque;
    uint32_t cant_bloques;
    uint32_t bloques_directorio;
} t_superbloque;

typedef struct __attribute__((packed)) {
    uint8_t estado;
    char nombre[23];
    uint32_t tamanio;
    uint32_t bloque_inicial;
} t_entrada_directorio;

typedef struct t_filesystem t_filesystem;

t_filesystem* filesystem_inicializar(
    const char* path,
    uint32_t cant_bloques,
    uint32_t tam_bloque,
    uint32_t bloques_directorio
);

void filesystem_destruir(t_filesystem* filesystem);

bool filesystem_guardar_metadata(t_filesystem* filesystem);

bool filesystem_guardar_checkpoint(
    t_filesystem* filesystem,
    const char* nombre,
    const void* contenido,
    uint32_t tamanio
);

bool filesystem_cargar_checkpoint(
    t_filesystem* filesystem,
    const char* nombre,
    void** contenido,
    uint32_t* tamanio
);

bool filesystem_eliminar_checkpoint(
    t_filesystem* filesystem,
    const char* nombre
);

#endif