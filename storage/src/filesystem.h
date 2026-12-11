#ifndef FILESYSTEM_H_
#define FILESYSTEM_H_

#include <stdbool.h>
#include <stdint.h>

#include <commons/log.h>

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

typedef enum {
    FILESYSTEM_ERROR_NINGUNO,
    FILESYSTEM_ERROR_DIRECTORIO,
    FILESYSTEM_ERROR_FAT,
    FILESYSTEM_ERROR_OTRO
} t_filesystem_error;

typedef struct t_filesystem t_filesystem;
typedef struct t_journal t_journal;

t_filesystem* filesystem_inicializar(
    const char* path,
    uint32_t cant_bloques,
    uint32_t tam_bloque,
    uint32_t bloques_directorio,
    uint32_t retardo_acceso_bloque
);

void filesystem_destruir(t_filesystem* filesystem);

void filesystem_asignar_journal(
    t_filesystem* filesystem,
    t_journal* journal
);

void filesystem_asignar_logger(
    t_filesystem* filesystem,
    t_log* logger
);

bool filesystem_recuperar_journal(
    t_filesystem* filesystem
);

bool filesystem_guardar_metadata(
    t_filesystem* filesystem
);

t_filesystem_error filesystem_obtener_ultimo_error(
    t_filesystem* filesystem
);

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

bool filesystem_obtener_tamanio_checkpoint(
    t_filesystem* filesystem,
    const char* nombre,
    uint32_t* tamanio
);

bool filesystem_obtener_superbloque(
    t_filesystem* filesystem,
    t_superbloque* superbloque
);

void filesystem_listar_directorio(t_filesystem* filesystem);

bool filesystem_cat(
    t_filesystem* filesystem,
    const char* nombre,
    uint32_t cantidad
);

void filesystem_info(t_filesystem* filesystem);

void filesystem_ls(t_filesystem* filesystem);

#endif