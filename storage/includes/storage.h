#ifndef STORAGE_H_
#define STORAGE_H_

#include "config.h"
#include <stdint.h>
#include <stdio.h>

#define MAGIC_NUMBER "FAT32_TRAIN"
#define MAGIC_NUMBER_SIZE 11

FILE* abrir_storage(t_storage_config* config);
void inicializar_storage(t_storage_config* config);
int buscar_checkpoint(FILE* archivo, const t_storage_config* config, const char* nombre);
int buscar_entrada_libre(FILE* archivo, const t_storage_config* config);

typedef struct
{
    char magic_number[MAGIC_NUMBER_SIZE];
    uint32_t tam_bloque;
    uint32_t cant_bloques;
    uint32_t bloques_directorio;
} t_superbloque;

typedef struct
{
    uint8_t estado;
    char nombre[23];
    uint32_t tamanio;
    uint32_t primer_bloque;
} t_entrada_directorio;

int escribir_entrada_directorio(
    FILE* archivo,
    const t_storage_config* config,
    int indice,
    const t_entrada_directorio* entrada
);

#endif