#include "placa_server.h"
#include "placa_handlers.h"
#include <pthread.h>
#include <signal.h>

static volatile sig_atomic_t placa_ejecutando = 1;

void solicitar_cierre_placa(void) {
    placa_ejecutando = 0;
}

typedef struct {
    t_contexto_placa* ctx;
    int socket_cliente;
} t_hilo_cliente;

static void* atender_cliente(void* arg) {
    t_hilo_cliente* hilo_info = (t_hilo_cliente*)arg;
    t_contexto_placa* ctx = hilo_info->ctx;
    int socket_cliente = hilo_info->socket_cliente;
    free(hilo_info);

    int modulo_id, core_id = 0;
    if (!recibir_handshake(socket_cliente, &modulo_id, &core_id)) {
        log_error(ctx->logger, "Fallo al recibir handshake");
        liberarSocket(socket_cliente);
        return NULL;
    }
    
    if (modulo_id == CORE) {
        if (core_id < 0) {
            log_error(ctx->logger, "CORE con ID invalido (%d) intento conectarse", core_id);
            enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
            liberarSocket(socket_cliente);
            return NULL;
        }
        if (core_id < 10) {
            ctx->socket_cores[core_id] = socket_cliente;
        }
        log_info(ctx->logger, "## Módulo: CORE %d", core_id);
    } else if (modulo_id == PLANIFICADOR) {
        log_info(ctx->logger, "## Módulo: PLANIFICADOR");
    } else {
        log_error(ctx->logger, "Modulo desconocido intento conectarse");
        enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
        liberarSocket(socket_cliente);
        return NULL;
    }
    
    enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);

    while (1) {
        int op_code = recibir_operacion(socket_cliente);
        if (op_code <= 0) {
            if (modulo_id == CORE) {
                log_info(ctx->logger, "Cliente CORE %d desconectado (socket %d)", core_id, socket_cliente);
                if (core_id >= 0 && core_id < 10 && ctx->socket_cores[core_id] == socket_cliente) {
                    ctx->socket_cores[core_id] = -1;
                }
            } else {
                log_info(ctx->logger, "Cliente PLANIFICADOR desconectado (socket %d)", socket_cliente);
            }
            liberarSocket(socket_cliente);
            break;
        }

        switch (op_code) {
            case MENSAJE:
                if (modulo_id == PLANIFICADOR) procesar_mensaje_planificador(ctx, socket_cliente);
                else if (modulo_id == CORE) procesar_mensaje_core(ctx, socket_cliente, core_id);
                break;
            case CREAR_JOB:
                if (modulo_id == PLANIFICADOR) procesar_crear_job(ctx, socket_cliente);
                break;
            case PEDIR_TAM_PAGINA:
                if (modulo_id == CORE) procesar_pedir_tam_pagina(ctx, socket_cliente);
                break;
            case LEER_INSTRUCCION:
                if (modulo_id == CORE) procesar_leer_instruccion(ctx, socket_cliente, core_id);
                break;
            case PEDIR_MARCO:
                if (modulo_id == CORE) procesar_pedir_marco(ctx, socket_cliente, core_id);
                break;
            case RESOLVER_PAGE_FAULT:
                if (modulo_id == PLANIFICADOR) procesar_resolver_page_fault(ctx, socket_cliente);
                break;
            case LEER_MEMORIA:
                if (modulo_id == CORE || modulo_id == PLANIFICADOR) procesar_leer_memoria(ctx, socket_cliente, core_id);
                break;
            case ESCRIBIR_MEMORIA:
                if (modulo_id == CORE || modulo_id == PLANIFICADOR) procesar_escribir_memoria(ctx, socket_cliente, core_id);
                break;
            case ASIGNAR_ESPACIO:
                if (modulo_id == PLANIFICADOR) procesar_asignar_espacio(ctx, socket_cliente);
                break;
            case LIBERAR_ESPACIO:
                if (modulo_id == PLANIFICADOR) procesar_liberar_espacio(ctx, socket_cliente);
                break;
            case FINALIZAR_JOB:
                if (modulo_id == PLANIFICADOR) procesar_finalizar_job(ctx, socket_cliente);
                break;
            case DESLOCKEO_PAGINAS:
                if (modulo_id == PLANIFICADOR || modulo_id == CORE) procesar_deslockeo_paginas(ctx, socket_cliente);
                break;
            default:
                log_warning(ctx->logger, "Operacion desconocida recibida");
                break;
        }
    }
    return NULL;
}

void iniciar_servidor_placa(t_contexto_placa* ctx) {
    char* puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");
    ctx->socket_servidor = abrir_conexion(puerto_escucha);
    if (ctx->socket_servidor == -1) {
        log_error(ctx->logger, "Fallo al iniciar servidor de Placa");
        exit(EXIT_FAILURE);
    }

    log_info(ctx->logger, "Servidor Placa escuchando en el puerto %s", puerto_escucha);
    placa_ejecutando = 1;
    while (placa_ejecutando) {
        int socket_cliente = aceptar_pedidos(ctx->socket_servidor);
        if (socket_cliente == -1) {
            if (!placa_ejecutando) break;
            continue;
        }
        t_hilo_cliente* hilo_info = malloc(sizeof(t_hilo_cliente));
        hilo_info->ctx = ctx;
        hilo_info->socket_cliente = socket_cliente;
        pthread_t hilo;
        pthread_create(&hilo, NULL, atender_cliente, hilo_info);
        pthread_detach(hilo);
    }
}
