#include "core_init.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void validar_y_cargar_configuracion(t_contexto_core* ctx, char* config_path) {
    ctx->config = config_create(config_path);
    if (ctx->config == NULL) {
        printf("Error: No se encontro el archivo de configuracion.\n");
        exit(EXIT_FAILURE);
    }
    
    char* level_log = "INFO";
    if (config_has_property(ctx->config, "LOG_LEVEL")) {
        level_log = config_get_string_value(ctx->config, "LOG_LEVEL");
    }
    char log_name[50];
    char log_file[60];
    sprintf(log_name, "CORE_%d", ctx->id_core);
    sprintf(log_file, "CORE_%d.log", ctx->id_core);
    ctx->logger = log_create(log_file, log_name, 1, log_level_from_string(level_log));

    if (!config_has_property(ctx->config, "IP_PLANIFICADOR") || 
        !config_has_property(ctx->config, "PUERTO_PLANIFICADOR") || 
        !config_has_property(ctx->config, "IP_PLACA") || 
        !config_has_property(ctx->config, "PUERTO_PLACA")) {
        log_error(ctx->logger, "Error: Faltan claves criticas en el archivo de configuracion.");
        finalizar_entorno_core(ctx);
        exit(EXIT_FAILURE);
    }
}

void inicializar_entorno_core(t_contexto_core* ctx, char* config_path, int id_core) {
    memset(ctx, 0, sizeof(t_contexto_core));
    ctx->socket_planificador = -1;
    ctx->socket_placa = -1;
    ctx->id_core = id_core;
    validar_y_cargar_configuracion(ctx, config_path);
}

void finalizar_entorno_core(t_contexto_core* ctx) {
    if (ctx == NULL) return;

    if (ctx->socket_planificador != -1) {
        liberarSocket(ctx->socket_planificador);
        ctx->socket_planificador = -1;
    }
    if (ctx->socket_placa != -1) {
        liberarSocket(ctx->socket_placa);
        ctx->socket_placa = -1;
    }
    if (ctx->logger != NULL) {
        log_destroy(ctx->logger);
        ctx->logger = NULL;
    }
    if (ctx->config != NULL) {
        config_destroy(ctx->config);
        ctx->config = NULL;
    }
}

static void conectar_con_planificador(t_contexto_core* ctx) {
    char* ip = config_get_string_value(ctx->config, "IP_PLANIFICADOR");
    char* puerto = config_get_string_value(ctx->config, "PUERTO_PLANIFICADOR");
    
    ctx->socket_planificador = conectar(ip, puerto);
    if (ctx->socket_planificador != -1) {
        int resp = realizar_handshake(ctx->socket_planificador, CORE, ctx->id_core);
        atender_respuesta_handshake(resp, ctx->logger, "Planificador");
        if (resp != HANDSHAKE_EXITOSO) {
            finalizar_entorno_core(ctx);
            exit(EXIT_FAILURE);
        }
    } else {
        log_error(ctx->logger, "Error conectando al Planificador");
        finalizar_entorno_core(ctx);
        exit(EXIT_FAILURE);
    }
}

static void conectar_con_placa(t_contexto_core* ctx) {
    char* ip = config_get_string_value(ctx->config, "IP_PLACA");
    char* puerto = config_get_string_value(ctx->config, "PUERTO_PLACA");
    
    ctx->socket_placa = conectar(ip, puerto);
    if (ctx->socket_placa != -1) {
        int resp = realizar_handshake(ctx->socket_placa, CORE, ctx->id_core);
        atender_respuesta_handshake(resp, ctx->logger, "Placa");
        if (resp != HANDSHAKE_EXITOSO) {
            finalizar_entorno_core(ctx);
            exit(EXIT_FAILURE);
        }
        
        t_buffer* buf = buffer_create();
        enviar_paquete(ctx->socket_placa, PEDIR_TAM_PAGINA, buf);
        buffer_destroy(buf);
        
        int op = recibir_operacion(ctx->socket_placa);
        if (op == PEDIR_TAM_PAGINA) {
            t_buffer* resp_buf = recibir_buffer(ctx->socket_placa);
            t_buffer_reader* reader = buffer_reader_create(resp_buf);
            ctx->tam_pagina = buffer_read_int(reader);
            log_info(ctx->logger, "Tamaño de Pagina configurado: %d", ctx->tam_pagina);
            buffer_reader_destroy(reader);
            buffer_destroy(resp_buf);
        }
    } else {
        log_error(ctx->logger, "Error conectando a la Placa");
        finalizar_entorno_core(ctx);
        exit(EXIT_FAILURE);
    }
}

void conectar_con_servidores_core(t_contexto_core* ctx) {
    conectar_con_planificador(ctx);
    conectar_con_placa(ctx);
}
