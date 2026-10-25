#include "planificador_server.h"
#include "planificador_syscalls.h"
#include "planificador_sched.h"
#include "planificador_sched_internals.h"
#include "planificador_proceso_inicial.h"
#include <commons/string.h>
#include "planificador_handlers.h"

void* atender_cliente(void* arg);
void* hilo_escuchar_placa(void* arg);

void iniciar_servidor_planificador(t_contexto_planificador* ctx) {
    pthread_t th_loader, th_labeler, th_logger;
    pthread_create(&th_loader, NULL, hilo_servicio_loader, ctx);
    pthread_detach(th_loader);
    pthread_create(&th_labeler, NULL, hilo_servicio_labeler, ctx);
    pthread_detach(th_labeler);
    pthread_create(&th_logger, NULL, hilo_servicio_logger, ctx);
    pthread_detach(th_logger);

    char* puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");
    ctx->socket_servidor = abrir_conexion(puerto_escucha);
    if (ctx->socket_servidor == -1) {
        log_error(ctx->logger, "Fallo al iniciar servidor de Planificador");
        exit(EXIT_FAILURE);
    }

    log_info(ctx->logger, "Servidor escuchando en %s", puerto_escucha);
    while (1) {
        int socket_cliente = aceptar_pedidos(ctx->socket_servidor);
        if (socket_cliente != -1) {
            t_hilo_cliente* hilo_info = malloc(sizeof(t_hilo_cliente));
            hilo_info->ctx = ctx;
            hilo_info->socket_cliente = socket_cliente;
            pthread_t hilo;
            pthread_create(&hilo, NULL, atender_cliente, hilo_info);
            pthread_detach(hilo);
        }
    }
}

void conectar_con_servidores(t_contexto_planificador* ctx) {
    char* ip_placa = config_get_string_value(ctx->config, "IP_PLACA");
    char* puerto_placa = config_get_string_value(ctx->config, "PUERTO_PLACA");
    char* ip_storage = config_get_string_value(ctx->config, "IP_STORAGE");
    char* puerto_storage = config_get_string_value(ctx->config, "PUERTO_STORAGE");

    int intentos_placa = 0;
    while (intentos_placa < 10) {
        ctx->socket_placa = conectar(ip_placa, puerto_placa);
        if (ctx->socket_placa != -1) {
            int resp = realizar_handshake(ctx->socket_placa, PLANIFICADOR, 0);
            atender_respuesta_handshake(resp, ctx->logger, "PLACA");
            break;
        }
        intentos_placa++;
        sleep(1);
    }

    int intentos_storage = 0;
    while (intentos_storage < 20) {
        ctx->socket_storage = conectar(ip_storage, puerto_storage);
        if (ctx->socket_storage != -1) {
            int resp = realizar_handshake(ctx->socket_storage, PLANIFICADOR, 0);
            atender_respuesta_handshake(resp, ctx->logger, "STORAGE");
            break;
        }
        intentos_storage++;
        sleep(1);
    }
}

void iniciar_comunicacion_con_placa(t_contexto_planificador* ctx, int pid, char* path_codigo) {
  t_buffer* buffer = buffer_create();
  buffer_add_int(buffer, pid);
  buffer_add_string(buffer, path_codigo);
  enviar_paquete(ctx->socket_placa, PATH_CODIGO, buffer);
}

void iniciar_comunicacion_con_core(t_contexto_planificador* ctx){
  t_pcb_core proceso_inicial;
  inicializar_contexto_ejecucion(&proceso_inicial.ctx_ejecucion);
  proceso_inicial.id_proceso = 0;
  comunicar_a_Core_proceso_inicial(proceso_inicial,ctx);
  // log_info(ctx->logger,"##(%d) Se crea el Job - Estado : %s",proceso_inicial.id_proceso,)
}

void* hilo_escuchar_placa(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;
    while(1) {
        int op_code = recibir_operacion(ctx->socket_placa);
        if (op_code == RESOLVER_PAGE_FAULT) {
            t_buffer* buffer = recibir_buffer(ctx->socket_placa);
            t_buffer_reader* reader = buffer_reader_create(buffer);
            int pid = buffer_read_int(reader);
            log_info(ctx->logger, "Placa resolvio PAGE_FAULT para PID %d, moviendo a READY", pid);
            
            t_pcb* pcb_desbloqueado = NULL;
            pthread_mutex_lock(&ctx->m_blocked);
            for (int i = 0; i < list_size(ctx->cola_blocked); i++) {
                t_pcb* pcb = list_get(ctx->cola_blocked, i);
                if (pcb->pid == pid) {
                    pcb_desbloqueado = list_remove(ctx->cola_blocked, i);
                    break;
                }
            }
            pthread_mutex_unlock(&ctx->m_blocked);
            
            if (pcb_desbloqueado != NULL) {
                encolar_en_ready(ctx, pcb_desbloqueado);
            }
            
            buffer_reader_destroy(reader);
            buffer_destroy(buffer);
        } else if (op_code <= 0) {
            log_error(ctx->logger, "Placa desconectada");
            break;
        }
    }
    return NULL;
}

void* atender_cliente(void* arg) {
    t_hilo_cliente* hilo_info = (t_hilo_cliente*)arg;
    t_contexto_planificador* ctx = hilo_info->ctx;
    int socket_cliente = hilo_info->socket_cliente;
    free(hilo_info);

    int modulo_id, core_id;
    if (recibir_handshake(socket_cliente, &modulo_id, &core_id)) {
        if (modulo_id == CORE) {
            enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
            log_info(ctx->logger, "## Módulo: CORE %d conectado", core_id);
            pthread_mutex_lock(&ctx->m_cores);
            ctx->socket_cores[core_id] = socket_cliente;
            ctx->core_libre[core_id] = true;
            ctx->core_pid[core_id] = -1;
            pthread_mutex_unlock(&ctx->m_cores);
            sem_post(&ctx->sem_cores_libres);
        } else {
            enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
            liberarSocket(socket_cliente);
            return NULL;
        }
    } else {
        liberarSocket(socket_cliente);
        return NULL;
    }

    while (1) {
        int op_code = recibir_operacion(socket_cliente);
        if (op_code <= 0) {
            log_info(ctx->logger, "Desconexión de CORE %d", core_id);
            pthread_mutex_lock(&ctx->m_cores);
            ctx->socket_cores[core_id] = -1;
            ctx->core_libre[core_id] = false;
            ctx->core_pid[core_id] = -1;
            pthread_mutex_unlock(&ctx->m_cores);
            liberarSocket(socket_cliente);
            break;
        }


        switch (op_code) {
            case FIN_QUANTUM:
                manejar_fin_quantum(ctx, socket_cliente, core_id);
                break;
            case FIN_PROCESO:
                manejar_fin_proceso(ctx, socket_cliente, core_id);
                break;
            case PAGE_FAULT:
                manejar_page_fault(ctx, socket_cliente, core_id);
                break;
            case SYSCALL_LOAD_BATCH:
            case SYSCALL_LABEL:
            case SYSCALL_REPORT:
            case SYSCALL_SAVE_CHECKPOINT:
            case SYSCALL_LOAD_CHECKPOINT:
            case SYSCALL_DELETE_CHECKPOINT:
                manejar_syscalls_bloqueantes(ctx, socket_cliente, core_id, op_code);
                break;
            case SYSCALL_INIT_JOB:
                manejar_init_job(ctx, socket_cliente);
                break;
            case SYSCALL_ALLOC:
                manejar_alloc(ctx, socket_cliente);
                break;
            case SYSCALL_FREE:
                manejar_free(ctx, socket_cliente);
                break;
            default:
                break;
        }
    }
    return NULL;
}

