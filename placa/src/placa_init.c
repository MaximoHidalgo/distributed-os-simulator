#include "placa_init.h"
#include "placa_offload.h"
#include "placa_paginacion.h"

static void validar_y_cargar_configuracion(t_contexto_placa* ctx, char* config_path) {
    ctx->config = config_create(config_path);
    if (ctx->config == NULL) {
        printf("Error: No se encontro el archivo de configuracion.\n");
        exit(EXIT_FAILURE);
    }
    
    char* level_log = "INFO";
    if (config_has_property(ctx->config, "LOG_LEVEL")) {
        level_log = config_get_string_value(ctx->config, "LOG_LEVEL");
    }
    ctx->logger = log_create("PLACA.log", "PLACA", 1, log_level_from_string(level_log));

    if (!config_has_property(ctx->config, "PUERTO_ESCUCHA") ||
        !config_has_property(ctx->config, "TAM_MEMORIA") ||
        !config_has_property(ctx->config, "TAM_PAGINA") ||
        !config_has_property(ctx->config, "ALGORITMO_REEMPLAZO") ||
        !config_has_property(ctx->config, "PATH_INSTRUCCIONES") ||
        !config_has_property(ctx->config, "PATH_OFFLOAD") ||
        !config_has_property(ctx->config, "TAM_OFFLOAD")) {
        
        log_error(ctx->logger, "Error: Faltan claves criticas en el archivo de configuracion.");
        log_destroy(ctx->logger);
        config_destroy(ctx->config);
        exit(EXIT_FAILURE);
    }

    ctx->tam_memoria = config_get_int_value(ctx->config, "TAM_MEMORIA");
    ctx->tam_pagina = config_get_int_value(ctx->config, "TAM_PAGINA");
    ctx->algoritmo_reemplazo = config_get_string_value(ctx->config, "ALGORITMO_REEMPLAZO");
    ctx->path_instrucciones = config_get_string_value(ctx->config, "PATH_INSTRUCCIONES");
    ctx->path_offload = config_get_string_value(ctx->config, "PATH_OFFLOAD");
    ctx->tam_offload = config_get_int_value(ctx->config, "TAM_OFFLOAD");

    if (config_has_property(ctx->config, "RETARDO_MEMORIA")) {
        ctx->retardo_memoria = config_get_int_value(ctx->config, "RETARDO_MEMORIA");
    } else {
        ctx->retardo_memoria = 0;
        log_warning(ctx->logger, "Falta RETARDO_MEMORIA, asumiendo 0");
    }

    if (config_has_property(ctx->config, "RETARDO_OFFLOAD")) {
        ctx->retardo_offload = config_get_int_value(ctx->config, "RETARDO_OFFLOAD");
    } else {
        ctx->retardo_offload = 0;
        log_warning(ctx->logger, "Falta RETARDO_OFFLOAD, asumiendo 0");
    }
}

void inicializar_entorno_placa(t_contexto_placa* ctx, char* config_path) {
    for (int i = 0; i < 10; i++) ctx->socket_cores[i] = -1;
    validar_y_cargar_configuracion(ctx, config_path);
    pthread_mutex_init(&ctx->m_paginacion, NULL);
    pthread_mutex_init(&ctx->m_offload_file, NULL);
    pthread_mutex_init(&ctx->m_memoria_ram, NULL);
    ctx->instrucciones_por_pid = dictionary_create();
    inicializar_archivo_offload(ctx);
    inicializar_paginacion(ctx);
}
