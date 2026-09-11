#ifndef STORAGE_CONFIG_H_
#define STORAGE_CONFIG_H_

#include <stdint.h>

typedef struct
{
    char* puerto_escucha;
    char* log_level;
    char* path_storage;

    uint32_t cant_bloques;
    uint32_t tam_bloque;
    uint32_t bloques_directorio;

    uint32_t retardo_acceso_bloque;
    uint32_t retardo_commit;

} t_storage_config;


t_storage_config* cargar_configuracion(char* path);

void destruir_configuracion(t_storage_config* config);

#endif