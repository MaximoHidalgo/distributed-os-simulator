#include "core_utils.h"
#include "ciclo_instruccion.h"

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
        exit(EXIT_FAILURE);
    }
}

void inicializar_entorno_core(t_contexto_core* ctx, char* config_path, int id_core) {
    ctx->id_core = id_core;
    validar_y_cargar_configuracion(ctx, config_path);
}

void conectar_con_servidores_core(t_contexto_core* ctx) {
    char* ip_planificador = config_get_string_value(ctx->config, "IP_PLANIFICADOR");
    char* puerto_planificador = config_get_string_value(ctx->config, "PUERTO_PLANIFICADOR");
    char* ip_placa = config_get_string_value(ctx->config, "IP_PLACA");
    char* puerto_placa = config_get_string_value(ctx->config, "PUERTO_PLACA");

    ctx->socket_planificador = conectar(ip_planificador, puerto_planificador);
    if (ctx->socket_planificador != -1) {
        int resp = realizar_handshake(ctx->socket_planificador, CORE, ctx->id_core);
        atender_respuesta_handshake(resp, ctx->logger, "PLANIFICADOR");
    } else {
        log_error(ctx->logger, "Error conectando al Planificador");
        exit(EXIT_FAILURE);
    }

    ctx->socket_placa = conectar(ip_placa, puerto_placa);
    if (ctx->socket_placa != -1) {
        int resp = realizar_handshake(ctx->socket_placa, CORE, ctx->id_core);
        atender_respuesta_handshake(resp, ctx->logger, "PLACA");
        
        // Pedir tamanio de pagina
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
        exit(EXIT_FAILURE);
    }
}

void iniciar_ciclo_y_esperar_fin(t_contexto_core* ctx) {
    log_info(ctx->logger, "Core listo y esperando dispatch del Planificador...");
    
    while (1) {
        int op_code = recibir_operacion(ctx->socket_planificador);
        if (op_code <= 0) {
            log_error(ctx->logger, "Planificador desconectado");
            break;
        }

        switch (op_code) {
            case EJECUTAR_PROCESO: {
                t_buffer* buffer = recibir_buffer(ctx->socket_planificador);
                t_buffer_reader* reader = buffer_reader_create(buffer);
                int jid = buffer_read_int(reader);
                t_contexto_ejecucion ctx_ejecucion = buffer_read_contexto(reader);
                buffer_reader_destroy(reader);
                buffer_destroy(buffer);

                log_info(ctx->logger, "Iniciando ejecucion JID: %d con PC: %d", jid, ctx_ejecucion.PC);
                
                enviar_codigo(ctx->socket_planificador, EJECUTANDO_PROCESO);

                t_job_actual job;
                job.jid = jid;
                job.ctx_ejecucion = &ctx_ejecucion;

                ejecutar_ciclo_de_instruccion(&job, ctx);
                break;
            }
            default:
                log_warning(ctx->logger, "Operacion desconocida recibida del Planificador (%d)", op_code);
                break;
        }
    }
}
