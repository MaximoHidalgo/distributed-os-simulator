#include "planificador_core.h"
#include "planificador_handlers.h"
#include "planificador_sched.h"

static uint64_t next_dispatch_id = 1;

static t_core* buscar_core_unlocked(t_contexto_planificador* ctx, int core_id, int* index) {
    for (int i = 0; i < list_size(ctx->cores); i++) {
        t_core* core = list_get(ctx->cores, i);
        if (core->id == core_id) {
            if (index != NULL) *index = i;
            return core;
        }
    }
    return NULL;
}

bool registrar_core(t_contexto_planificador* ctx, int core_id, int socket) {
    t_core* core = malloc(sizeof(t_core));
    if (core == NULL) {
        log_error(ctx->logger, "No se pudo reservar memoria para CORE %d", core_id);
        return false;
    }
    core->id = core_id;
    core->socket = socket;
    core->libre = true;
    core->pid = -1;
    core->dispatch_id = 0;

    pthread_mutex_lock(&ctx->m_cores);
    if (buscar_core_unlocked(ctx, core_id, NULL) != NULL) {
        pthread_mutex_unlock(&ctx->m_cores);
        free(core);
        return false;
    }
    list_add(ctx->cores, core);
    pthread_mutex_unlock(&ctx->m_cores);
    return true;
}

void desconectar_core(t_contexto_planificador* ctx, int core_id, int socket) {
    pthread_mutex_lock(&ctx->m_cores);
    int index;
    t_core* core = buscar_core_unlocked(ctx, core_id, &index);
    if (core != NULL && core->socket == socket) {
        list_remove(ctx->cores, index);
        free(core);
    }
    pthread_mutex_unlock(&ctx->m_cores);
}

bool enviar_paquete_a_core(t_contexto_planificador* ctx, int core_id, int codigo, t_buffer* buffer) {
    pthread_mutex_lock(&ctx->m_cores);
    t_core* core = buscar_core_unlocked(ctx, core_id, NULL);
    bool enviado = core != NULL && core->socket != -1;
    if (enviado) enviar_paquete(core->socket, codigo, buffer);
    pthread_mutex_unlock(&ctx->m_cores);
    return enviado;
}

bool despachar_proceso_a_core(t_contexto_planificador* ctx, int core_id, int pid, t_buffer* buffer,uint64_t* out_dispatch_id) {
    pthread_mutex_lock(&ctx->m_cores);
    t_core* core = buscar_core_unlocked(ctx, core_id, NULL);
    bool enviado = core != NULL && core->socket != -1;
    if (enviado) {
        core->libre = false;
        core->pid = pid;
        core->dispatch_id = next_dispatch_id++;
         if (out_dispatch_id != NULL) {
            *out_dispatch_id = core->dispatch_id;
        }
        enviar_paquete(core->socket, EJECUTAR_PROCESO, buffer);
    }
    pthread_mutex_unlock(&ctx->m_cores);
    return enviado;
}

int obtener_core_libre(t_contexto_planificador* ctx) {
    pthread_mutex_lock(&ctx->m_cores);
    for (int i = 0; i < list_size(ctx->cores); i++) {
        t_core* core = list_get(ctx->cores, i);
        if (core->socket != -1 && core->libre) {
            core->libre = false;
            pthread_mutex_unlock(&ctx->m_cores);
            return core->id;
        }
    }
    pthread_mutex_unlock(&ctx->m_cores);
    return -1;
}

void marcar_core_libre(t_contexto_planificador* ctx, int core_id) {
    pthread_mutex_lock(&ctx->m_cores);
    t_core* core = buscar_core_unlocked(ctx, core_id, NULL);
    if (core != NULL) {
        core->libre = true;
        core->pid = -1;
        core->dispatch_id = 0;
    }
    pthread_mutex_unlock(&ctx->m_cores);
}

void marcar_core_ejecutando(t_contexto_planificador* ctx, int core_id, int pid) {
    pthread_mutex_lock(&ctx->m_cores);
    t_core* core = buscar_core_unlocked(ctx, core_id, NULL);
    if (core != NULL) {
        core->libre = false;
        core->pid = pid;
    }
    pthread_mutex_unlock(&ctx->m_cores);
}

bool enviar_interrupcion_si_ejecutando(t_contexto_planificador* ctx, int core_id, int pid, int codigo,uint64_t dispatch_id) {
    pthread_mutex_lock(&ctx->m_cores);
    t_core* core = buscar_core_unlocked(ctx, core_id, NULL);
    bool enviada = core != NULL && !core->libre && core->pid == pid && core->dispatch_id == dispatch_id;
    if (enviada) enviar_codigo(core->socket, codigo);
    pthread_mutex_unlock(&ctx->m_cores);
    return enviada;
}

static void invalidar_dispatch_core(t_contexto_planificador* ctx, int core_id) {
    pthread_mutex_lock(&ctx->m_cores);
    t_core* core = buscar_core_unlocked(ctx, core_id, NULL);
    if (core != NULL) {
        core->dispatch_id = 0;
    }
    pthread_mutex_unlock(&ctx->m_cores);
}

void* atender_core(void* arg) {
    t_hilo_cliente* hilo_info = (t_hilo_cliente*)arg;
    t_contexto_planificador* ctx = hilo_info->ctx;
    int socket_cliente = hilo_info->socket_cliente;
    free(hilo_info);

    int modulo_id, core_id;
    if (!recibir_handshake(socket_cliente, &modulo_id, &core_id)) {
        liberarSocket(socket_cliente);
        return NULL;
    }

    if (modulo_id != CORE || core_id < 0 || !registrar_core(ctx, core_id, socket_cliente)) {
        enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
        liberarSocket(socket_cliente);
        return NULL;
    }

    enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
    log_info(ctx->logger, "## Módulo: CORE %d conectado", core_id);
    sem_post(&ctx->sem_cores_libres);

    while (1) {
        int op_code = recibir_operacion(socket_cliente);
        if (op_code <= 0) {
            log_info(ctx->logger, "Desconexión de CORE %d", core_id);
            int pid_en_exec = -1;
            pthread_mutex_lock(&ctx->m_cores);
            t_core* core_actual = buscar_core_unlocked(ctx, core_id, NULL);
            if (core_actual != NULL && core_actual->socket == socket_cliente && !core_actual->libre) {
                pid_en_exec = core_actual->pid;
            }
            pthread_mutex_unlock(&ctx->m_cores);

            desconectar_core(ctx, core_id, socket_cliente);
            liberarSocket(socket_cliente);

            if (pid_en_exec != -1) {
                pthread_mutex_lock(&ctx->m_exec);
                t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid_en_exec);
                pthread_mutex_unlock(&ctx->m_exec);

                if (pcb != NULL) {
                    log_warning(ctx->logger, "## CORE %d desconectado mientras ejecutaba PID %d - Reencolando a READY", core_id, pid_en_exec);
                    pthread_mutex_lock(&ctx->m_placa_sync);
                    t_buffer* buf_deslock = buffer_create();
                    buffer_add_int(buf_deslock, pcb->pid);
                    enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
                    buffer_destroy(buf_deslock);
                    pthread_mutex_unlock(&ctx->m_placa_sync);

                    actualizar_estimacion_rafaga(ctx, pcb);
                    encolar_en_ready(ctx, pcb);
                }
            }
            break;
        }

        switch (op_code) {
            case FIN_QUANTUM:
                invalidar_dispatch_core(ctx, core_id);
                manejar_fin_quantum(ctx, socket_cliente, core_id);
                break;
            case FIN_PROCESO:
                invalidar_dispatch_core(ctx, core_id);
                manejar_fin_proceso(ctx, socket_cliente, core_id);
                break;
            case PAGE_FAULT:
                invalidar_dispatch_core(ctx, core_id);
                manejar_page_fault(ctx, socket_cliente, core_id);
                break;
            case SYSCALL_LOAD_BATCH:
            case SYSCALL_LABEL:
            case SYSCALL_REPORT:
            case SYSCALL_SAVE_CHECKPOINT:
            case SYSCALL_LOAD_CHECKPOINT:
            case SYSCALL_DELETE_CHECKPOINT:
                invalidar_dispatch_core(ctx, core_id);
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
