#include "planificador_sched.h"
#include "planificador_sched_internals.h"
#include "planificador_syscalls.h"
#include "planificador_core.h"
void iniciar_hilos_planificadores(t_contexto_planificador* ctx) {
    pthread_t thread_cp, thread_lp;
    pthread_create(&thread_cp, NULL, hilo_corto_plazo, ctx);
    pthread_detach(thread_cp);
    pthread_create(&thread_lp, NULL, hilo_largo_plazo, ctx);
    pthread_detach(thread_lp);
}

void* hilo_corto_plazo(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;

    while (1) {
        pthread_mutex_lock(&ctx->m_ready);

        // Si READY está vacía, no hay procesos para asignar a un core.
        // pthread_cond_wait duerme este hilo y libera m_ready mientras espera;
        // al recibir una señal, vuelve a tomar el mutex antes de continuar.
        // Se usa while para comprobar de nuevo la condición al despertar.
        while (list_is_empty(ctx->cola_ready)) {
            pthread_cond_wait(&ctx->cond_hilos_ready, &ctx->m_ready);
        }

        // Esperar por un core libre usando el semáforo
        pthread_mutex_unlock(&ctx->m_ready);
        sem_wait(&ctx->sem_cores_libres);
        pthread_mutex_lock(&ctx->m_ready);

        // Volver a verificar la cola ready por si las dudas (aunque no debería estar vacía)
        if (list_is_empty(ctx->cola_ready)) {
            pthread_mutex_unlock(&ctx->m_ready);
            sem_post(&ctx->sem_cores_libres); // Devolvemos el permiso
            continue;
        }

        int core_id = obtener_core_libre(ctx);
        if (core_id == -1) {
            pthread_mutex_unlock(&ctx->m_ready);
            continue;
        }

        // Extraemos el siguiente elemento según algoritmo
        t_pcb* pcb = seleccionar_proximo_ejecutar_unlocked(ctx);
        pthread_mutex_unlock(&ctx->m_ready);
        
        if (pcb == NULL) {
            marcar_core_libre(ctx, core_id);
            sem_post(&ctx->sem_cores_libres);
            continue;
        }

        cambiar_estado_pcb(ctx, pcb, ESTADO_EXEC);
        

        // Iniciar temporizador de ráfaga ANTES de despachar al Core para evitar race condition
        if (pcb->times->tiempo_en_ejecucion != NULL) {
            temporal_destroy(pcb->times->tiempo_en_ejecucion);
        }
        pcb->times->tiempo_en_ejecucion = temporal_create();

        pthread_mutex_lock(&ctx->m_exec);
        list_add(ctx->cola_exec, pcb);
        pthread_mutex_unlock(&ctx->m_exec);

        uint64_t dispatch_id = 0;

        t_buffer* buf = buffer_create();
        buffer_add_int(buf, pcb->pid);
        buffer_add_contexto(buf, &pcb->registros);
        bool enviado = despachar_proceso_a_core(ctx, core_id, pcb->pid, buf, &dispatch_id);
        buffer_destroy(buf);

        if (!enviado) {
            log_error(ctx->logger, "CORE %d se desconectó antes del despacho del PID %d", core_id, pcb->pid);
            pthread_mutex_lock(&ctx->m_exec);
            remover_de_cola_por_pid(ctx->cola_exec, pcb->pid);
            pthread_mutex_unlock(&ctx->m_exec);

            if (pcb->times->tiempo_en_ejecucion != NULL) {
                temporal_destroy(pcb->times->tiempo_en_ejecucion);
                pcb->times->tiempo_en_ejecucion = NULL;
            }
            encolar_en_ready(ctx, pcb);
            continue;
        }

        log_info(ctx->logger, "## Cambio de Contexto: Se ejecuta PCB PID: %d en CORE %d", pcb->pid, core_id);
        if (strcasecmp(ctx->algoritmo_planificacion, "RR") == 0) {
            t_argumentos_quantum* args = malloc(sizeof(t_argumentos_quantum));
            args->ctx = ctx;
            args->core_id = core_id;
            args->pid = pcb->pid;
            args->dispatch_id = dispatch_id; 
            pthread_t hilo_q;
            pthread_create(&hilo_q, NULL, hilo_timer_quantum, args);
            pthread_detach(hilo_q);
        }
    }
    return NULL;
}

void* hilo_largo_plazo(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;
    while(1) {
        sem_wait(&ctx->sem_new_jobs);
        sem_wait(&ctx->sem_multiprogramacion);
        
        pthread_mutex_lock(&ctx->m_new);
        t_pcb* pcb = list_remove(ctx->cola_new, 0);
        pthread_mutex_unlock(&ctx->m_new);
        
        if (pcb) {
            if (pcb->times->tiempo_espera_en_new) {
                pcb->times->acumulado_espera_new += temporal_gettime(pcb->times->tiempo_espera_en_new);
            }
            encolar_en_ready(ctx, pcb);
            
        }
    }
    return NULL;
}

void planificador_corto_plazo(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion){
  // char* tipo_algoritmo = config_get_string_value(ctx_comunicacion.config,"ALGORITMO_PLANIFICACION");
  // int code_algoritmo = obtener_codigo_de_algoritmo(tipo_algoritmo);
  // switch (code_algoritmo)
  // {
  //   case FIFO:
  //     planificar_segun_fifo(proceso);
  //   break;
  //   
  //   case RR:
  //   /* code */
  //   break;

  //   case HRRN:
  //   /* code */
  //   break;
  //   
  //   case ALGORITMO_PLANIFICACION_DESCONOCIDO:
  //     log_info(ctx_comunicacion.logger,"Algoritmo de planificacion desconocido");
  //   break;

  //   default:
  //     log_info(ctx_comunicacion.logger,"Problemas en la deteccion del algoritmo de planificacion");    
  //   break;
  // }
}



void planificar_segun_fifo(t_contexto_planificador* ctx){
  // pthread_mutex_lock(&ctx->m_ready);
  // t_pcb* pcb = list_remove(ctx->cola_ready, 0); // Tanto FIFO como RR toman el primero
  // pthread_mutex_unlock(&ctx->m_ready);
}

void actualizar_estimacion_rafaga(t_contexto_planificador* ctx, t_pcb* pcb) {
    if (pcb->times->tiempo_en_ejecucion != NULL) {
        int64_t t_real = temporal_gettime(pcb->times->tiempo_en_ejecucion);
        temporal_destroy(pcb->times->tiempo_en_ejecucion);
        pcb->times->tiempo_en_ejecucion = NULL;
        
        pcb->info_plani->estimacion_proxima_rafaga = ctx->hrrn_alfa * (double)t_real + (1.0 - ctx->hrrn_alfa) * pcb->info_plani->estimacion_proxima_rafaga;
        log_debug(ctx->logger, "PID %d, T_real = %ld, Nueva Estimacion = %f", pcb->pid, (long)t_real, pcb->info_plani->estimacion_proxima_rafaga);
    }
}

void encolar_en_ready(t_contexto_planificador* ctx, t_pcb* pcb) {
    if (pcb->times->tiempo_espera_en_ready != NULL) {
        temporal_destroy(pcb->times->tiempo_espera_en_ready);
    }
    pcb->times->tiempo_espera_en_ready = temporal_create();

    cambiar_estado_pcb(ctx, pcb, ESTADO_READY);
   
    
    pthread_mutex_lock(&ctx->m_ready);
    list_add(ctx->cola_ready, pcb);
    
    // Sort READY queue if HRRN
    if (strcasecmp(ctx->algoritmo_planificacion, "HRRN") == 0) {
        // We will implement sort later here or in selection
    }
    
    pthread_cond_signal(&ctx->cond_hilos_ready);
    pthread_mutex_unlock(&ctx->m_ready);
}

int obtener_codigo_de_algoritmo(char* tipo_algoritmo){
  if(strcasecmp(tipo_algoritmo,"FIFO")==0) return FIFO;
  else if(strcasecmp(tipo_algoritmo,"RR")==0) return RR;
  else if(strcasecmp(tipo_algoritmo,"HRRN")==0) return HRRN;
  else return ALGORITMO_PLANIFICACION_DESCONOCIDO;
}

void imprimir_estadisticas_job(t_contexto_planificador* ctx, t_pcb* pcb, const char* motivo) {
    int64_t actual_time = temporal_gettime(pcb->times->tiempo_estado_actual);
    
    log_info(ctx->logger, "## (%d) finalizó su ejecución con motivo de %s. Estadísticas: ", pcb->pid, motivo);
    log_info(ctx->logger, "======================================================================");
    log_info(ctx->logger, "========================= ESTADISTICAS ===============================");
    log_info(ctx->logger, "Tiempo total de ejecucion: %ld ms", (long)actual_time);
    log_info(ctx->logger, "Tiempo acumulado espera en READY: %ld ms", (long)pcb->times->acumulado_espera_ready);
    log_info(ctx->logger, "Tiempo acumulado en NEW: %ld ms", (long)pcb->times->acumulado_espera_new);
    log_info(ctx->logger, "Tamaño reservado de memoria dinamica: %d bytes", pcb->tamanioMaxMemDinamica);
    log_info(ctx->logger, "Cant. llamadas al sistema (syscalls): %d", pcb->cantidadesDeDatos->cantLlamadasAlSistema);
    log_info(ctx->logger, "Cant. page faults: %d", pcb->cantidadesDeDatos->cantPagFault);
    log_info(ctx->logger, "Cant. transiciones READY => EXEC: %d", pcb->cantidadesDeDatos->cantTransicionesReadyToExec);
    log_info(ctx->logger, "======================================================================");
}

t_pcb* seleccionar_proximo_ejecutar_unlocked(t_contexto_planificador* ctx) {
    if (list_is_empty(ctx->cola_ready)) return NULL;

        t_pcb* selected = NULL;
        if (strcasecmp(ctx->algoritmo_planificacion, "HRRN") == 0) {
            int max_index = 0;
            double max_rr = -1.0;
            
            for (int i = 0; i < list_size(ctx->cola_ready); i++) {
                t_pcb* p = list_get(ctx->cola_ready, i);
                int64_t w = temporal_gettime(p->times->tiempo_espera_en_ready);
                double s = p->info_plani->estimacion_proxima_rafaga;
                double rr = 1.0 + ((double)w / s);
                
                log_info(ctx->logger, "## (%d) - Prioridad HRRN calculada: %.2f - Estimación próxima ráfaga: %.2f",
                p->pid, rr, s);

                if (rr > max_rr) {
                    max_rr = rr;
                    max_index = i;
                }
            }
            selected = list_remove(ctx->cola_ready, max_index);
        } else { // FIFO o RR
            selected = list_remove(ctx->cola_ready, 0); 
        }
        
        if (selected) {
            selected->cantidadesDeDatos->cantTransicionesReadyToExec++;
            selected->times->acumulado_espera_ready += temporal_gettime(selected->times->tiempo_espera_en_ready);
        }
        return selected;
}
