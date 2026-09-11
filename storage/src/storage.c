#include "../includes/storage.h"

_Static_assert(
    sizeof(t_entrada_directorio) == 32,
    "t_entrada_directorio debe ocupar exactamente 32 bytes"
);

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define NOMBRE_ARCHIVO_STORAGE "storage.dat"

static uint32_t calcular_bloques_fat(
    const t_storage_config* config
)
{
    uint64_t tamanio_fat =
        (uint64_t) config->cant_bloques * sizeof(uint32_t);

    return (tamanio_fat + config->tam_bloque - 1)
           / config->tam_bloque;
}

static uint32_t calcular_entradas_directorio(
    const t_storage_config* config
)
{
    uint32_t tamanio_directorio =
        config->bloques_directorio * config->tam_bloque;

    return tamanio_directorio / 32;
}

static void escribir_superbloque(
    FILE* archivo,
    const t_storage_config* config
)
{
    uint8_t bloque[config->tam_bloque];

    memset(bloque, 0, config->tam_bloque);

    memcpy(bloque, MAGIC_NUMBER, MAGIC_NUMBER_SIZE);

    memcpy(bloque + 11, &config->tam_bloque, sizeof(uint32_t));
    memcpy(bloque + 15, &config->cant_bloques, sizeof(uint32_t));
    memcpy(bloque + 19, &config->bloques_directorio, sizeof(uint32_t));

    fseek(archivo, 0, SEEK_SET);

    if (fwrite(bloque, config->tam_bloque, 1, archivo) != 1)
    {
        perror("No se pudo escribir el superbloque");
        fclose(archivo);
        exit(EXIT_FAILURE);
    }

    fflush(archivo);
}

static void inicializar_fat(
    FILE* archivo,
    const t_storage_config* config
)
{
    uint32_t bloques_fat = calcular_bloques_fat(config);

    uint32_t primer_bloque_datos =
        1 + bloques_fat + config->bloques_directorio;

    uint32_t fat_entries_por_bloque =
        config->tam_bloque / sizeof(uint32_t);

    uint32_t fat[fat_entries_por_bloque];

    for (uint32_t bloque_fat = 0;
         bloque_fat < bloques_fat;
         bloque_fat++)
    {
        for (uint32_t i = 0; i < fat_entries_por_bloque; i++)
        {
            uint32_t entrada =
                bloque_fat * fat_entries_por_bloque + i;

            if (entrada < config->cant_bloques)
            {
                fat[i] =
                    (entrada < primer_bloque_datos)
                    ? 0x0FFFFFFE
                    : 0x00000000;
            }
            else
            {
                fat[i] = 0x00000000;
            }
        }

        uint32_t offset =
            (bloque_fat + 1) * config->tam_bloque;

        fseek(archivo, offset, SEEK_SET);

        if (fwrite(
                fat,
                sizeof(uint32_t),
                fat_entries_por_bloque,
                archivo
            ) != fat_entries_por_bloque)
        {
            perror("No se pudo escribir la FAT");
            fclose(archivo);
            exit(EXIT_FAILURE);
        }
    }

    fflush(archivo);
}

static void inicializar_directorio(
    FILE* archivo,
    const t_storage_config* config
)
{
    uint8_t bloque[config->tam_bloque];

    memset(bloque, 0, config->tam_bloque);

    uint32_t offset =
        (1 + calcular_bloques_fat(config))
        * config->tam_bloque;

    fseek(archivo, offset, SEEK_SET);

    for (uint32_t i = 0;
         i < config->bloques_directorio;
         i++)
    {
        if (fwrite(
                bloque,
                config->tam_bloque,
                1,
                archivo
            ) != 1)
        {
            perror("No se pudo inicializar el directorio");
            fclose(archivo);
            exit(EXIT_FAILURE);
        }
    }

    fflush(archivo);

    printf(
        "Entradas de directorio disponibles: %u\n",
        calcular_entradas_directorio(config)
    );
}

static long obtener_offset_entrada_directorio(
    int indice,
    const t_storage_config* config
)
{
    long inicio_directorio =
        (long)(1 + calcular_bloques_fat(config))
        * config->tam_bloque;

    return inicio_directorio + (long)indice * 32;
}

static int leer_entrada_directorio(
    FILE* archivo,
    const t_storage_config* config,
    int indice,
    t_entrada_directorio* entrada
)
{
    if (fseek(
            archivo,
            obtener_offset_entrada_directorio(indice, config),
            SEEK_SET
        ) != 0)
    {
        return -1;
    }

    if (fread(entrada, sizeof(t_entrada_directorio), 1, archivo) != 1)
    {
        return -1;
    }

    return 0;
}

int escribir_entrada_directorio(
    FILE* archivo,
    const t_storage_config* config,
    int indice,
    const t_entrada_directorio* entrada
)
{
    if (fseek(
            archivo,
            obtener_offset_entrada_directorio(indice, config),
            SEEK_SET
        ) != 0)
    {
        return -1;
    }

    if (fwrite(
            entrada,
            sizeof(t_entrada_directorio),
            1,
            archivo
        ) != 1)
    {
        return -1;
    }

    fflush(archivo);

    return 0;
}

int buscar_entrada_libre(
    FILE* archivo,
    const t_storage_config* config
)
{
    uint32_t cantidad_entradas =
        calcular_entradas_directorio(config);

    t_entrada_directorio entrada;

    for (uint32_t i = 0; i < cantidad_entradas; i++)
    {
        if (leer_entrada_directorio(
                archivo,
                config,
                i,
                &entrada
            ) != 0)
        {
            return -1;
        }

        if (entrada.estado == 0)
        {
            return i;
        }
    }

    return -1;
}

int buscar_checkpoint(
    FILE* archivo,
    const t_storage_config* config,
    const char* nombre
)
{
    uint32_t cantidad_entradas =
        calcular_entradas_directorio(config);

    t_entrada_directorio entrada;

    for (uint32_t i = 0; i < cantidad_entradas; i++)
    {
        if (leer_entrada_directorio(
                archivo,
                config,
                i,
                &entrada
            ) != 0)
        {
            return -1;
        }

        if (entrada.estado == 1 &&
            strcmp(entrada.nombre, nombre) == 0)
        {
            return i;
        }
    }

    return -1;
}

FILE* abrir_storage(t_storage_config* config)
{
    char path_storage[512];

    snprintf(
        path_storage,
        sizeof(path_storage),
        "%s/%s",
        config->path_storage,
        NOMBRE_ARCHIVO_STORAGE
    );

    FILE* archivo = fopen(path_storage, "r+b");

    if (archivo == NULL)
    {
        perror("No se pudo abrir el volumen de Storage");
        return NULL;
    }

    return archivo;
}

void inicializar_storage(t_storage_config* config)
{
    if (mkdir(config->path_storage, 0777) == -1)
    {
        struct stat st;

        if (stat(config->path_storage, &st) == -1 || !S_ISDIR(st.st_mode))
        {
            perror("No se pudo crear el directorio de Storage");
            exit(EXIT_FAILURE);
        }
    }

    char path_storage[512];

    snprintf(
        path_storage,
        sizeof(path_storage),
        "%s/%s",
        config->path_storage,
        NOMBRE_ARCHIVO_STORAGE
    );

    struct stat st;
    int archivo_nuevo = (stat(path_storage, &st) == -1);

    FILE* archivo = fopen(path_storage, "r+b");

    if (archivo == NULL && archivo_nuevo)
    {
        archivo = fopen(path_storage, "w+b");
    }

    if (archivo == NULL)
    {
        perror("No se pudo abrir el archivo de Storage");
        exit(EXIT_FAILURE);
    }

    uint64_t tamanio_volume =
        (uint64_t) config->cant_bloques * config->tam_bloque;

    uint32_t bloques_fat = calcular_bloques_fat(config);

    printf("Bloques de FAT: %u\n", bloques_fat);

    if (archivo_nuevo)
    {
        int fd = fileno(archivo);

        if (ftruncate(fd, (off_t) tamanio_volume) == -1)
        {
            perror("No se pudo dimensionar el volumen");
            fclose(archivo);
            exit(EXIT_FAILURE);
        }

        escribir_superbloque(archivo, config);
        inicializar_fat(archivo, config);
        inicializar_directorio(archivo, config);
    }

    printf("Tamaño entrada directorio: %zu\n",
       sizeof(t_entrada_directorio));
       
    fclose(archivo);

    printf("Archivo de Storage: %s\n", path_storage);
    printf("Tamaño esperado del volumen: %lu bytes\n", tamanio_volume);
}

