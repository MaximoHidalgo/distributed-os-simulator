#include "core_utils.h"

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
    } else {
        log_error(ctx->logger, "Error conectando a la Placa");
        exit(EXIT_FAILURE);
    }
}

static void procesar_mensaje_placa(t_contexto_core* ctx, int socket) {
    t_buffer* buffer = recibir_buffer(socket);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    char* mensaje = buffer_read_string(reader);
    log_info(ctx->logger, "PLACA DICE: %s", mensaje);
    
    // Si es FIN DE CICLO, registramos el final exitoso
    if (strcmp(mensaje, "FIN DE CICLO") == 0) {
        log_info(ctx->logger, "Ciclo de mensajes completado exitosamente!");
    }
    
    free(mensaje);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void iniciar_ciclo_y_esperar_fin(t_contexto_core* ctx) {
    log_info(ctx->logger, "Iniciando ciclo de mensajes...");
    
    // Ciclo 1: Enviar MENSAJE INICIAL A PLANIFICADOR
    t_buffer* buf_plani = buffer_create();
    char msg[100];
    sprintf(msg, "MENSAJE INICIAL A PLANIFICADOR DESDE CORE %d", ctx->id_core);
    buffer_add_string(buf_plani, msg);
    enviar_paquete(ctx->socket_planificador, MENSAJE, buf_plani);
    log_info(ctx->logger, "Mensaje inicial enviado a Planificador");

    // Ciclo 6: Escuchar respuesta final de la Placa
    while (1) {
        int op_code = recibir_operacion(ctx->socket_placa);
        if (op_code <= 0) {
            log_error(ctx->logger, "Placa desconectada");
            break;
        }

        switch (op_code) {
            case MENSAJE:
                procesar_mensaje_placa(ctx, ctx->socket_placa);
                break;
            default:
                log_warning(ctx->logger, "Operacion desconocida recibida de Placa");
                break;
        }
    }
}
