#include "planificador_handlers.h"
#include "planificador_syscalls.h"
#include "planificador_sched.h"
#include "proceso.h"
#include "planificador_core.h"
#include <commons/string.h>

static const char* nombre_syscall(int op_code) {
    switch (op_code) {
        case SYSCALL_LOAD_BATCH:        return "LOAD_BATCH";
        case SYSCALL_LABEL:             return "LABEL";
        case SYSCALL_REPORT:            return "REPORT";
        case SYSCALL_SAVE_CHECKPOINT:   return "SAVE_CHECKPOINT";
        case SYSCALL_LOAD_CHECKPOINT:   return "LOAD_CHECKPOINT";
        case SYSCALL_DELETE_CHECKPOINT: return "DELETE_CHECKPOINT";
        default:                        return "DESCONOCIDA";
    }
}

void manejar_fin_quantum(t_contexto_planificador* ctx, int socket_cliente, int core_id) {
    t_buffer* buf = recibir_buffer(socket_cliente);
    t_buffer_reader* r = buffer_reader_create(buf);
    int pid = buffer_read_int(r);
    int pc_val = buffer_read_int(r);
    int p0_val = buffer_read_int(r);
    int p1_val = buffer_read_int(r);
    int p2_val = buffer_read_int(r);
    int p3_val = buffer_read_int(r);
    int p4_val = buffer_read_int(r);
    int p5_val = buffer_read_int(r);
    int ax_val = buffer_read_int(r);
    int bx_val = buffer_read_int(r);
    int cx_val = buffer_read_int(r);
    int dx_val = buffer_read_int(r);
    int e1_val = buffer_read_int(r);
    int e2_val = buffer_read_int(r);
    int e3_val = buffer_read_int(r);
    
    buffer_reader_destroy(r);
    buffer_destroy(buf);
    
    log_info(ctx->logger, "## (%d) - Desalojado por fin de quantum", pid);

    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
    pthread_mutex_unlock(&ctx->m_exec);

    if (pcb != NULL) {
        actualizar_estimacion_rafaga(ctx, pcb);

        pcb->registros.PC = pc_val;
        pcb->registros.P0 = p0_val;
        pcb->registros.P1 = p1_val;
        pcb->registros.P2 = p2_val;
        pcb->registros.P3 = p3_val;
        pcb->registros.P4 = p4_val;
        pcb->registros.P5 = p5_val;
        pcb->registros.AX = ax_val;
        pcb->registros.BX = bx_val;
        pcb->registros.CX = cx_val;
        pcb->registros.DX = dx_val;
        pcb->registros.E1 = e1_val;
        pcb->registros.E2 = e2_val;
        pcb->registros.E3 = e3_val;

        
        encolar_en_ready(ctx, pcb);

        
    }

    marcar_core_libre(ctx, core_id);
    sem_post(&ctx->sem_cores_libres);
}

void manejar_fin_proceso(t_contexto_planificador* ctx, int socket_cliente, int core_id) {
    t_buffer* buf = recibir_buffer(socket_cliente);
    t_buffer_reader* r = buffer_reader_create(buf);
    int pid = buffer_read_int(r);
    int pc_val = buffer_read_int(r);
    int p0_val = buffer_read_int(r);
    int p1_val = buffer_read_int(r);
    int p2_val = buffer_read_int(r);
    int p3_val = buffer_read_int(r);
    int p4_val = buffer_read_int(r);
    int p5_val = buffer_read_int(r);
    int ax_val = buffer_read_int(r);
    int bx_val = buffer_read_int(r);
    int cx_val = buffer_read_int(r);
    int dx_val = buffer_read_int(r);
    int e1_val = buffer_read_int(r);
    int e2_val = buffer_read_int(r);
    int e3_val = buffer_read_int(r);
    
    buffer_reader_destroy(r);
    buffer_destroy(buf);

    log_debug(ctx->logger, "## PCB PID %d finalizó su ejecución en CORE %d", pid, core_id);
    
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
    pthread_mutex_unlock(&ctx->m_exec);        

    if (pcb != NULL) {
        actualizar_estimacion_rafaga(ctx, pcb);

        pcb->registros.PC = pc_val;
        pcb->registros.P0 = p0_val;
        pcb->registros.P1 = p1_val;
        pcb->registros.P2 = p2_val;
        pcb->registros.P3 = p3_val;
        pcb->registros.P4 = p4_val;
        pcb->registros.P5 = p5_val;
        pcb->registros.AX = ax_val;
        pcb->registros.BX = bx_val;
        pcb->registros.CX = cx_val;
        pcb->registros.DX = dx_val;
        pcb->registros.E1 = e1_val;
        pcb->registros.E2 = e2_val;
        pcb->registros.E3 = e3_val;

    if (strcmp(pcb->motivo_fin, "EXIT") == 0) {
        pcb->cantidadesDeDatos->cantLlamadasAlSistema++;
        log_info(ctx->logger, "## (%d) - Solicitó syscall: EXIT", pcb->pid);
        }

        cambiar_estado_pcb(ctx, pcb, ESTADO_EXIT);
        
        pthread_mutex_lock(&ctx->m_exit);
        list_add(ctx->cola_exit, pcb);
        pthread_mutex_unlock(&ctx->m_exit);
        
        imprimir_estadisticas_job(ctx, pcb, pcb->motivo_fin);

        //log_info(ctx->logger, "## Finaliza el proceso PID: %d (Pasa a EXIT)", pcb->pid); SE LOGUEA CUANDO TENGA LA FUNCION CAMBIAR ESTADO
        
        pthread_mutex_lock(&ctx->m_placa_sync);
        t_buffer* buf_placa = buffer_create();
        buffer_add_int(buf_placa, pcb->pid);
        enviar_paquete(ctx->socket_placa, FINALIZAR_JOB, buf_placa);
        buffer_destroy(buf_placa);
        pthread_mutex_unlock(&ctx->m_placa_sync);

        sem_post(&ctx->sem_multiprogramacion);
    }

    marcar_core_libre(ctx, core_id);
    sem_post(&ctx->sem_cores_libres);
}

typedef struct {
    t_contexto_planificador* ctx;
    int pid;
    int pagina_fault;
} t_pf_args;

static void* hilo_resolver_page_fault(void* arg) {
    t_pf_args* args = (t_pf_args*)arg;
    t_contexto_planificador* ctx = args->ctx;
    int pid = args->pid;
    int pagina_fault = args->pagina_fault;
    free(args);

    pthread_mutex_lock(&ctx->m_placa_sync);
    t_buffer* b_placa = buffer_create();
    buffer_add_int(b_placa, pid);
    buffer_add_int(b_placa, pagina_fault);
    enviar_paquete(ctx->socket_placa, RESOLVER_PAGE_FAULT, b_placa);
    buffer_destroy(b_placa);

    int op = recibir_operacion(ctx->socket_placa);
    if (op == RESOLVER_PAGE_FAULT) {
        t_buffer* resp = recibir_buffer(ctx->socket_placa);
        buffer_destroy(resp);
    }
    pthread_mutex_unlock(&ctx->m_placa_sync);

    log_debug(ctx->logger, "Placa resolvio PAGE_FAULT para PID %d, moviendo a READY", pid);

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
    return NULL;
}

void manejar_page_fault(t_contexto_planificador* ctx, int socket_cliente, int core_id) {
    t_buffer* buf = recibir_buffer(socket_cliente);
    t_buffer_reader* r = buffer_reader_create(buf);
    int pid = buffer_read_int(r);
    
    
    int pc_val = buffer_read_int(r);
    int p0_val = buffer_read_int(r);
    int p1_val = buffer_read_int(r);
    int p2_val = buffer_read_int(r);
    int p3_val = buffer_read_int(r);
    int p4_val = buffer_read_int(r);
    int p5_val = buffer_read_int(r);
    int ax_val = buffer_read_int(r);
    int bx_val = buffer_read_int(r);
    int cx_val = buffer_read_int(r);
    int dx_val = buffer_read_int(r);
    int e1_val = buffer_read_int(r);
    int e2_val = buffer_read_int(r);
    int e3_val = buffer_read_int(r);
    int pagina_fault = buffer_read_int(r);
    buffer_reader_destroy(r);
    buffer_destroy(buf);
    
    log_info(ctx->logger, "## Page Fault PID: %d - Pagina: %d", pid, pagina_fault);
    
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
    pthread_mutex_unlock(&ctx->m_exec);
    
    if (pcb != NULL) {
        actualizar_estimacion_rafaga(ctx, pcb);
        pcb->cantidadesDeDatos->cantPagFault++;
        
        pcb->registros.PC = pc_val;
        pcb->registros.P0 = p0_val;
        pcb->registros.P1 = p1_val;
        pcb->registros.P2 = p2_val;
        pcb->registros.P3 = p3_val;
        pcb->registros.P4 = p4_val;
        pcb->registros.P5 = p5_val;
        pcb->registros.AX = ax_val;
        pcb->registros.BX = bx_val;
        pcb->registros.CX = cx_val;
        pcb->registros.DX = dx_val;
        pcb->registros.E1 = e1_val;
        pcb->registros.E2 = e2_val;
        pcb->registros.E3 = e3_val;
        
        cambiar_estado_pcb(ctx, pcb,ESTADO_BLOCKED);
        
        
        pthread_mutex_lock(&ctx->m_blocked);
        list_add(ctx->cola_blocked, pcb);
        pthread_mutex_unlock(&ctx->m_blocked);
        
        t_pf_args* pf_args = malloc(sizeof(t_pf_args));
        pf_args->ctx = ctx;
        pf_args->pid = pid;
        pf_args->pagina_fault = pagina_fault;
        pthread_t th_pf;
        pthread_create(&th_pf, NULL, hilo_resolver_page_fault, pf_args);
        pthread_detach(th_pf);
    }
    
    marcar_core_libre(ctx, core_id);
    sem_post(&ctx->sem_cores_libres);
}

void manejar_syscalls_bloqueantes(t_contexto_planificador* ctx, int socket_cliente, int core_id, int op_code) {
    t_buffer* buf = recibir_buffer(socket_cliente);
    t_buffer_reader* r = buffer_reader_create(buf);
    int pid = buffer_read_int(r);

    log_info(ctx->logger, "## (%d) - Solicitó syscall: %s", pid, nombre_syscall(op_code));
    
    incrementar_syscall(ctx, pid);
    
    int pc_val = buffer_read_int(r);
    int p0_val = buffer_read_int(r);
    int p1_val = buffer_read_int(r);
    int p2_val = buffer_read_int(r);
    int p3_val = buffer_read_int(r);
    int p4_val = buffer_read_int(r);
    int p5_val = buffer_read_int(r);
    int ax_val = buffer_read_int(r);
    int bx_val = buffer_read_int(r);
    int cx_val = buffer_read_int(r);
    int dx_val = buffer_read_int(r);
    int e1_val = buffer_read_int(r);
    int e2_val = buffer_read_int(r);
    int e3_val = buffer_read_int(r);
    
    char* param = buffer_read_string(r);
    int cant_fisicas = buffer_read_int(r);
    t_list* fisicas = list_create();
    for (int i=0; i<cant_fisicas; i++) {
        t_traduccion_fisica* f = malloc(sizeof(t_traduccion_fisica));
        f->dir_fisica = buffer_read_int(r);
        f->tam_a_leer = buffer_read_int(r);
        list_add(fisicas, f);
    }

    buffer_reader_destroy(r);
    buffer_destroy(buf);
    
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
    pthread_mutex_unlock(&ctx->m_exec);
    
    if (pcb != NULL) {
        actualizar_estimacion_rafaga(ctx, pcb);
        
        pcb->registros.PC = pc_val;
        pcb->registros.P0 = p0_val;
        pcb->registros.P1 = p1_val;
        pcb->registros.P2 = p2_val;
        pcb->registros.P3 = p3_val;
        pcb->registros.P4 = p4_val;
        pcb->registros.P5 = p5_val;
        pcb->registros.AX = ax_val;
        pcb->registros.BX = bx_val;
        pcb->registros.CX = cx_val;
        pcb->registros.DX = dx_val;
        pcb->registros.E1 = e1_val;
        pcb->registros.E2 = e2_val;
        pcb->registros.E3 = e3_val;
        
        cambiar_estado_pcb(ctx, pcb, ESTADO_BLOCKED);
        
        
        pthread_mutex_lock(&ctx->m_blocked);
        list_add(ctx->cola_blocked, pcb);
        pthread_mutex_unlock(&ctx->m_blocked);
        
        t_syscall_args* s_args = malloc(sizeof(t_syscall_args));
        s_args->ctx = ctx;
        s_args->pcb = pcb;
        s_args->operacion = op_code;
        s_args->param = string_duplicate(param);
        s_args->fisicas = fisicas;
        if (op_code == SYSCALL_LOAD_BATCH) {
            pthread_mutex_lock(&ctx->m_loader);
            list_add(ctx->cola_loader, s_args);
            pthread_mutex_unlock(&ctx->m_loader);
            sem_post(&ctx->sem_loader);
        } else if (op_code == SYSCALL_LABEL) {
            pthread_mutex_lock(&ctx->m_labeler);
            list_add(ctx->cola_labeler, s_args);
            pthread_mutex_unlock(&ctx->m_labeler);
            sem_post(&ctx->sem_labeler);
        } else if (op_code == SYSCALL_REPORT) {
            pthread_mutex_lock(&ctx->m_logger);
            list_add(ctx->cola_logger, s_args);
            pthread_mutex_unlock(&ctx->m_logger);
            sem_post(&ctx->sem_logger);
        } else if (op_code == SYSCALL_SAVE_CHECKPOINT || op_code == SYSCALL_LOAD_CHECKPOINT || op_code == SYSCALL_DELETE_CHECKPOINT) {
            pthread_t hilo_syscall;
            pthread_create(&hilo_syscall, NULL, hilo_manejo_checkpoint, s_args);
            pthread_detach(hilo_syscall);
        }
    } else {
        list_destroy_and_destroy_elements(fisicas, free);
    }
    
    free(param);
    
    marcar_core_libre(ctx, core_id);
    sem_post(&ctx->sem_cores_libres);
}

void manejar_init_job(t_contexto_planificador* ctx, int socket_cliente) {
    t_buffer* buf = recibir_buffer(socket_cliente);
    t_buffer_reader* r = buffer_reader_create(buf);
    int pid = buffer_read_int(r);
    char* path = buffer_read_string(r);
    buffer_reader_destroy(r);
    buffer_destroy(buf);

    incrementar_syscall(ctx, pid);
    
    log_info(ctx->logger, "## (%d) - Solicitó syscall: INIT_JOB", pid);

    log_debug(ctx->logger, "## Solicitud de INIT_JOB recibida. Archivo: %s", path);
    
    pthread_mutex_lock(&ctx->m_cores);
    enviar_codigo(socket_cliente, OPERACION_SYSCALL_INIT_JOB_EXITOSO);
    pthread_mutex_unlock(&ctx->m_cores);

    ingresar_proceso_al_sistema(ctx, path);
    
    free(path);
}

void manejar_alloc(t_contexto_planificador* ctx, int socket_cliente) {
    t_buffer* buf = recibir_buffer(socket_cliente);
    t_buffer_reader* r = buffer_reader_create(buf);
    int pid = buffer_read_int(r);
    int tamanio = buffer_read_int(r);
    buffer_reader_destroy(r);
    buffer_destroy(buf);
    
    incrementar_syscall(ctx, pid);
    //incrementar_alloc(ctx, pid, tamanio);
    
    log_info(ctx->logger, "## (%d) - Solicitó syscall: ALLOC", pid);
    log_debug(ctx->logger, "## Solicitud de ALLOC recibida. PID: %d, Tamaño: %d", pid, tamanio);
    
    pthread_mutex_lock(&ctx->m_placa_sync);
    t_buffer* buf_placa = buffer_create();
    buffer_add_int(buf_placa, pid);
    buffer_add_int(buf_placa, tamanio);
    enviar_paquete(ctx->socket_placa, ASIGNAR_ESPACIO, buf_placa);
    buffer_destroy(buf_placa);
    
    int op_placa = recibir_operacion(ctx->socket_placa);
    if (op_placa == OPERACION_ASIGNAR_ESPACIO_EXITOSO) {
        int op_respuesta_placa = recibir_operacion(ctx->socket_placa);
        t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
        if (op_respuesta_placa != DIRECCION_ASIGNADA) {
            log_error(ctx->logger,
                      "Respuesta inesperada de Placa para ALLOC (PID %d): se esperaba el paquete DIRECCION_ASIGNADA y llegó el opcode %d",
                      pid, op_respuesta_placa);
            buffer_destroy(buf_resp_placa);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            establecer_motivo_fin(ctx, pid, "ERROR_PROTOCOLO_PLACA");
            pthread_mutex_lock(&ctx->m_cores);
            enviar_codigo(socket_cliente, OPERACION_SYSCALL_ALLOC_ERROR_PROTOCOLO);
            pthread_mutex_unlock(&ctx->m_cores);
            return;
        }

        t_buffer_reader* rp = buffer_reader_create(buf_resp_placa);
        int dir_logica = buffer_read_int(rp);
        buffer_reader_destroy(rp);
        buffer_destroy(buf_resp_placa);
        pthread_mutex_unlock(&ctx->m_placa_sync);
        registrar_alloc(ctx, pid, dir_logica, tamanio);
        t_buffer* buf_resp_core = buffer_create();
        buffer_add_int(buf_resp_core, dir_logica);
        pthread_mutex_lock(&ctx->m_cores);
        enviar_paquete(socket_cliente, OPERACION_SYSCALL_ALLOC_EXITOSO, buf_resp_core);
        pthread_mutex_unlock(&ctx->m_cores);
        buffer_destroy(buf_resp_core);
        log_info(ctx->logger, "## (%d) - Syscall ALLOC exitosa - Tamaño: %d - Dirección lógica: %d",
                 pid, tamanio, dir_logica);
    } else {
        pthread_mutex_unlock(&ctx->m_placa_sync);
        establecer_motivo_fin(ctx, pid, "OUT_OF_MEMORY");
        pthread_mutex_lock(&ctx->m_cores);
        enviar_codigo(socket_cliente, OPERACION_SYSCALL_ALLOC_FALLIDO);
        pthread_mutex_unlock(&ctx->m_cores);
    }
}

void manejar_free(t_contexto_planificador* ctx, int socket_cliente) {
    t_buffer* buf = recibir_buffer(socket_cliente);
    t_buffer_reader* r = buffer_reader_create(buf);
    int pid = buffer_read_int(r);
    int dir_logica = buffer_read_int(r);
    buffer_reader_destroy(r);
    buffer_destroy(buf);
    
    incrementar_syscall(ctx, pid);

    log_info(ctx->logger, "## (%d) - Solicitó syscall: FREE", pid);
    log_debug(ctx->logger, "## Solicitud de FREE recibida. PID: %d, Dir Logica: %d", pid, dir_logica);
    
    pthread_mutex_lock(&ctx->m_placa_sync);
    t_buffer* buf_placa = buffer_create();
    buffer_add_int(buf_placa, pid);
    buffer_add_int(buf_placa, dir_logica);
    enviar_paquete(ctx->socket_placa, LIBERAR_ESPACIO, buf_placa);
    buffer_destroy(buf_placa);
    
    (void)recibir_operacion(ctx->socket_placa);
    pthread_mutex_unlock(&ctx->m_placa_sync);

    registrar_free(ctx, pid, dir_logica);
    
    t_buffer* buf_resp_core = buffer_create();
    pthread_mutex_lock(&ctx->m_cores);
    enviar_paquete(socket_cliente, OPERACION_SYSCALL_FREE_EXITOSO, buf_resp_core);
    pthread_mutex_unlock(&ctx->m_cores);
    buffer_destroy(buf_resp_core);
}

