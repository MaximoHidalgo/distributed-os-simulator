#include "proceso.h"
#include <stdlib.h>
#include "planificador_server.h" // For variables like logger, socket_placa if needed
// Or "estructuras_planificador.h" and enum_general.h
// Wait, I can just rely on proceso.h 

int next_jid = 0;

void inicializar_contexto_ejecucion(t_contexto_ejecucion* ctx_ejecucion){
  ctx_ejecucion->PC = 0; //1 //direccion de la sig instruccion
  ctx_ejecucion->P0 = 0; //2
  ctx_ejecucion->P1 = 0; //3
  ctx_ejecucion->P2 = 0; //4
  ctx_ejecucion->P3 = 0; //5
  ctx_ejecucion->P4 = 0; //6
  ctx_ejecucion->P5 = 0; //7
  ctx_ejecucion->AX = 0; //8
  ctx_ejecucion->BX = 0; //9
  ctx_ejecucion->CX = 0; //10
  ctx_ejecucion->DX = 0; //11
  ctx_ejecucion->E1 = 0; //12
  ctx_ejecucion->E2 = 0; //13
  ctx_ejecucion->E3 = 0; //14
}

t_pcb* crear_pcb(t_contexto_planificador* ctx, int pid) {
    t_pcb* pcb = malloc(sizeof(t_pcb));
    if (pcb == NULL) {
        log_error(ctx->logger, "Error al asignar memoria para el PCB PID %d", pid);
        return NULL;
    }
    
    pcb->info_plani = malloc(sizeof(t_inf_planificacion));
    pcb->info_plani->id_proceso = pid;
    pcb->info_plani->estado_proceso_actual = ESTADO_NEW;
    pcb->info_plani->estado_proceso_anterior = SIN_ESTADO;
    pcb->info_plani->estimacion_proxima_rafaga = ctx->estimacion_inicial;
    pcb->info_plani->prioridad_proceso = 2; 

    pcb->times = malloc(sizeof(t_registroDeTiempo));
    pcb->times->tiempo_espera_en_ready = NULL;
    pcb->times->tiempo_en_ejecucion = NULL;
    pcb->times->tiempo_estado_anterior = temporal_create();
    temporal_stop(pcb->times->tiempo_estado_anterior);
    pcb->times->tiempo_estado_actual = temporal_create();
    pcb->times->tiempo_espera_en_new = temporal_create();
    
    pcb->times->acumulado_espera_ready = 0;
    pcb->times->acumulado_espera_new = 0;
    pcb->times->acumulado_ejecucion = 0;

    pcb->cantidadesDeDatos = malloc(sizeof(t_cantidadesDeInteres));
    pcb->cantidadesDeDatos->cantLlamadasAlSistema = 0;
    pcb->cantidadesDeDatos->cantPagFault = 0;
    pcb->cantidadesDeDatos->cantTransicionesReadyToExec = 0;

    pcb->tamanioMaxMemDinamica = 0;
    pcb->pid = pid;
    pcb->estado = ESTADO_NEW; 
    pcb->quantum = ctx->quantum;

    inicializar_contexto_ejecucion((t_contexto_ejecucion*)&pcb->registros);

    return pcb;
}

t_pcb* remover_de_cola_por_pid(t_list* cola, int pid) {
    for (int i = 0; i < list_size(cola); i++) {
        t_pcb* pcb = list_get(cola, i);
        if (pcb->pid == pid) {
            return list_remove(cola, i);
        }
    }
    return NULL;
}

t_pcb* buscar_pcb_en_cola(t_list* cola, int pid) {
    for (int i = 0; i < list_size(cola); i++) {
        t_pcb* pcb = list_get(cola, i);
        if (pcb->pid == pid) return pcb;
    }
    return NULL;
}

int obtener_core_libre(t_contexto_planificador* ctx) {
    pthread_mutex_lock(&ctx->m_cores);
    for (int i = 0; i < 10; i++) {
        if (ctx->socket_cores[i] != -1 && ctx->core_libre[i]) {
            ctx->core_libre[i] = false;
            pthread_mutex_unlock(&ctx->m_cores);
            return i;
        }
    }
    pthread_mutex_unlock(&ctx->m_cores);
    return -1;
}

void ingresar_proceso_al_sistema(t_contexto_planificador* ctx, char* path) {
    int pid = next_jid++;

    t_pcb* pcb = crear_pcb(ctx, pid);
    if (pcb == NULL) return;

    t_buffer* buf_placa = buffer_create();
    buffer_add_int(buf_placa, pid);
    buffer_add_string(buf_placa, path);
    enviar_paquete(ctx->socket_placa, CREAR_JOB, buf_placa);
    buffer_destroy(buf_placa);
    
    int op_placa = recibir_operacion(ctx->socket_placa);
    if (op_placa != HANDSHAKE_EXITOSO && op_placa != CHECKPOINT_OK) {
        log_error(ctx->logger, "Error al inicializar Job %d en Placa", pid);
    }

    pthread_mutex_lock(&ctx->m_new);
    list_add(ctx->cola_new, pcb);
    pthread_mutex_unlock(&ctx->m_new);

    log_info(ctx->logger, "## Se crea el proceso PID: %d en NEW", pcb->pid);
    sem_post(&ctx->sem_new_jobs);
}

void incrementar_syscall(t_contexto_planificador* ctx, int pid) {
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = buscar_pcb_en_cola(ctx->cola_exec, pid);
    if (pcb != NULL) {
        pcb->cantidadesDeDatos->cantLlamadasAlSistema++;
    }
    pthread_mutex_unlock(&ctx->m_exec);
}

void incrementar_alloc(t_contexto_planificador* ctx, int pid, int tamanio) {
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = buscar_pcb_en_cola(ctx->cola_exec, pid);
    if (pcb != NULL) {
        pcb->tamanioMaxMemDinamica += tamanio;
    }
    pthread_mutex_unlock(&ctx->m_exec);
}
