#include "../includes/config.h"

#include <stdlib.h>

#include <commons/config.h>
#include <commons/string.h>

t_storage_config* cargar_configuracion(char* path)
{
    t_config* archivo_config = config_create(path);

    if (archivo_config == NULL)
        return NULL;

    t_storage_config* config = malloc(sizeof(t_storage_config));

    if (config == NULL)
    {
        config_destroy(archivo_config);
        return NULL;
    }

    config->puerto_escucha = string_duplicate(
        config_get_string_value(archivo_config, "PUERTO_ESCUCHA")
    );

    config->log_level = string_duplicate(
        config_get_string_value(archivo_config, "LOG_LEVEL")
    );

    config->path_storage = string_duplicate(
        config_get_string_value(archivo_config, "PATH_STORAGE")
    );

    config->cant_bloques =
        config_get_int_value(archivo_config, "CANT_BLOQUES");

    config->tam_bloque =
        config_get_int_value(archivo_config, "TAM_BLOQUE");

    config->bloques_directorio =
        config_get_int_value(archivo_config, "BLOQUES_DIRECTORIO");

    config->retardo_acceso_bloque =
        config_get_int_value(archivo_config, "RETARDO_ACCESO_BLOQUE");

    config->retardo_commit =
        config_get_int_value(archivo_config, "RETARDO_COMMIT");

    config_destroy(archivo_config);

    return config;
}

void destruir_configuracion(t_storage_config* config)
{
    if (config == NULL)
        return;

    free(config->puerto_escucha);
    free(config->log_level);
    free(config->path_storage);

    free(config);
}