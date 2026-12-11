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

    pcb->tamanioActualMemDinamica = 0;
    pcb->tamanioMaxMemDinamica = 0;
    pcb->asignaciones_activas = dictionary_create();
    strncpy(pcb->motivo_fin, "EXIT", sizeof(pcb->motivo_fin) - 1);
    pcb->motivo_fin[sizeof(pcb->motivo_fin) - 1] = '\0';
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

void ingresar_proceso_al_sistema(t_contexto_planificador* ctx, char* path) {
    pthread_mutex_lock(&ctx->m_new);
    int pid = next_jid++;
    pthread_mutex_unlock(&ctx->m_new);

    t_pcb* pcb = crear_pcb(ctx, pid);
    if (pcb == NULL) return;

    pthread_mutex_lock(&ctx->m_placa_sync);
    t_buffer* buf_placa = buffer_create();
    buffer_add_int(buf_placa, pid);
    buffer_add_string(buf_placa, path);
    enviar_paquete(ctx->socket_placa, CREAR_JOB, buf_placa);
    buffer_destroy(buf_placa);
    (void)recibir_operacion(ctx->socket_placa);
    pthread_mutex_unlock(&ctx->m_placa_sync);

    pthread_mutex_lock(&ctx->m_new);
    list_add(ctx->cola_new, pcb);
    pthread_mutex_unlock(&ctx->m_new);

    log_info(ctx->logger, "## (%d) Se crea el Job - Estado: NEW", pcb->pid);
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
        pcb->tamanioActualMemDinamica += tamanio;
        if (pcb->tamanioActualMemDinamica > pcb->tamanioMaxMemDinamica) {
            pcb->tamanioMaxMemDinamica = pcb->tamanioActualMemDinamica;
        }
    }
    pthread_mutex_unlock(&ctx->m_exec);
}

void registrar_alloc(t_contexto_planificador* ctx, int pid, int dir_logica, int tamanio) {
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = buscar_pcb_en_cola(ctx->cola_exec, pid);
    if (pcb != NULL) {
        if (pcb->asignaciones_activas != NULL) {
            char key_dir[20];
            snprintf(key_dir, sizeof(key_dir), "%d", dir_logica);
            int* prev = dictionary_remove(pcb->asignaciones_activas, key_dir);
            if (prev != NULL) {
                pcb->tamanioActualMemDinamica -= *prev;
                free(prev);
            }
            int* ptr_tam = malloc(sizeof(int));
            if (ptr_tam != NULL) {
                *ptr_tam = tamanio;
                dictionary_put(pcb->asignaciones_activas, key_dir, ptr_tam);
            }
        }
        pcb->tamanioActualMemDinamica += tamanio;
        if (pcb->tamanioActualMemDinamica > pcb->tamanioMaxMemDinamica) {
            pcb->tamanioMaxMemDinamica = pcb->tamanioActualMemDinamica;
        }
    }
    pthread_mutex_unlock(&ctx->m_exec);
}

void registrar_free(t_contexto_planificador* ctx, int pid, int dir_logica) {
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = buscar_pcb_en_cola(ctx->cola_exec, pid);
    if (pcb != NULL && pcb->asignaciones_activas != NULL) {
        char key_dir[20];
        snprintf(key_dir, sizeof(key_dir), "%d", dir_logica);
        int* ptr_tam = dictionary_remove(pcb->asignaciones_activas, key_dir);
        if (ptr_tam != NULL) {
            pcb->tamanioActualMemDinamica -= *ptr_tam;
            if (pcb->tamanioActualMemDinamica < 0) {
                pcb->tamanioActualMemDinamica = 0;
            }
            free(ptr_tam);
        }
    }
    pthread_mutex_unlock(&ctx->m_exec);
}

void destruir_pcb(t_pcb* pcb) {
    if (pcb == NULL) return;
    if (pcb->asignaciones_activas != NULL) {
        dictionary_destroy_and_destroy_elements(pcb->asignaciones_activas, free);
    }
    if (pcb->times != NULL) {
        if (pcb->times->tiempo_estado_anterior != NULL) temporal_destroy(pcb->times->tiempo_estado_anterior);
        if (pcb->times->tiempo_estado_actual != NULL) temporal_destroy(pcb->times->tiempo_estado_actual);
        if (pcb->times->tiempo_en_ejecucion != NULL) temporal_destroy(pcb->times->tiempo_en_ejecucion);
        if (pcb->times->tiempo_espera_en_ready != NULL) temporal_destroy(pcb->times->tiempo_espera_en_ready);
        if (pcb->times->tiempo_espera_en_new != NULL) temporal_destroy(pcb->times->tiempo_espera_en_new);
        free(pcb->times);
    }
    if (pcb->info_plani != NULL) {
        free(pcb->info_plani);
    }
    if (pcb->cantidadesDeDatos != NULL) {
        free(pcb->cantidadesDeDatos);
    }
    free(pcb);
}

void establecer_motivo_fin(t_contexto_planificador* ctx, int pid, const char* motivo) {
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = buscar_pcb_en_cola(ctx->cola_exec, pid);
    if (pcb != NULL) {
        strncpy(pcb->motivo_fin, motivo, sizeof(pcb->motivo_fin) - 1);
        pcb->motivo_fin[sizeof(pcb->motivo_fin) - 1] = '\0';
    }
    pthread_mutex_unlock(&ctx->m_exec);
}

const char* estado_a_string(t_estado estado) {
    switch (estado) {
        case ESTADO_NEW:     return "NEW";
        case ESTADO_READY:   return "READY";
        case ESTADO_EXEC:    return "EXEC";
        case ESTADO_BLOCKED: return "BLOCKED"; 
        case ESTADO_EXIT:    return "EXIT";
        default:             return "DESCONOCIDO";
    }
}

void cambiar_estado_pcb(t_contexto_planificador* ctx, t_pcb* pcb, t_estado nuevo_estado) {
    t_estado anterior = pcb->estado;
    if (anterior == nuevo_estado) return;
    pcb->estado = nuevo_estado;
    log_info(ctx->logger, "## (%d) Pasa del estado %s al estado %s",
             pcb->pid, estado_a_string(anterior), estado_a_string(nuevo_estado));
}