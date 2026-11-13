#include "planificador_core.h"
#include "planificador_handlers.h"

void* atender_core(void* arg) {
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
