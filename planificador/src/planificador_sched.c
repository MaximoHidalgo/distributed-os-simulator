#include "planificador_sched.h"
#include "planificador_sched_internals.h"
#include "planificador_syscalls.h"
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

        // Esperar mientras la cola de READY esté vacía
        while (list_is_empty(ctx->cola_ready)) {
            pthread_cond_wait(&ctx->cond_hilos_ready, &ctx->m_ready);
        }

        // Esperar por un core libre usando el semáforo
        pthread_mutex_unlock(&ctx->m_ready);
        sem_wait(&ctx->sem_cores_libres);
        pthread_mutex_lock(&ctx->m_ready);

        // Volver a verificar la cola ready por si las dudas (aunque no debería estar vacía)
        if (list_is_empty(ctx->cola_ready)) {
            sem_post(&ctx->sem_cores_libres); // Devolvemos el permiso
            continue;
        }

        int core_id = obtener_core_libre(ctx);
        if (core_id == -1) {
            continue;
        }

        // Extraemos el siguiente elemento según algoritmo
        t_pcb* pcb = seleccionar_proximo_ejecutar_unlocked(ctx);
        pthread_mutex_unlock(&ctx->m_ready);
        
        if (pcb == NULL) continue;

        pcb->estado = ESTADO_EXEC;

        pthread_mutex_lock(&ctx->m_exec);
        list_add(ctx->cola_exec, pcb);
        pthread_mutex_unlock(&ctx->m_exec);

        log_info(ctx->logger, "## Cambio de Contexto: Se ejecuta PCB PID: %d en CORE %d", pcb->pid, core_id);

        // Envío de paquete al Core
        t_buffer* buf = buffer_create();
        buffer_add_int(buf, pcb->pid);
        buffer_add_int(buf, pcb->quantum);

        // Enviar los registros inicializados / actualizados
        buffer_add_int(buf, pcb->registros.PC);
        buffer_add_int(buf, pcb->registros.P0);
        buffer_add_int(buf, pcb->registros.P1);
        buffer_add_int(buf, pcb->registros.P2);
        buffer_add_int(buf, pcb->registros.P3);
        buffer_add_int(buf, pcb->registros.P4);
        buffer_add_int(buf, pcb->registros.P5);
        buffer_add_int(buf, pcb->registros.AX);
        buffer_add_int(buf, pcb->registros.BX);
        buffer_add_int(buf, pcb->registros.CX);
        buffer_add_int(buf, pcb->registros.DX);
        buffer_add_int(buf, pcb->registros.E1);
        buffer_add_int(buf, pcb->registros.E2);
        buffer_add_int(buf, pcb->registros.E3);


        enviar_paquete(ctx->socket_cores[core_id], EJECUTAR_PROCESO, buf);
        buffer_destroy(buf);
        
        pthread_mutex_lock(&ctx->m_cores);
        ctx->core_pid[core_id] = pcb->pid;
        pthread_mutex_unlock(&ctx->m_cores);

        if (strcasecmp(ctx->algoritmo_planificacion, "RR") == 0) {
            t_argumentos_quantum* args = malloc(sizeof(t_argumentos_quantum));
            args->ctx = ctx;
            args->core_id = core_id;
            args->pid = pcb->pid;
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
            log_info(ctx->logger, "## Ingresa PCB PID %d a READY", pcb->pid);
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
        log_info(ctx->logger, "PID %d, T_real = %ld, Nueva Estimacion = %f", pcb->pid, (long)t_real, pcb->info_plani->estimacion_proxima_rafaga);
    }
}

void encolar_en_ready(t_contexto_planificador* ctx, t_pcb* pcb) {
    if (pcb->times->tiempo_espera_en_ready != NULL) {
        temporal_destroy(pcb->times->tiempo_espera_en_ready);
    }
    pcb->times->tiempo_espera_en_ready = temporal_create();
    pcb->estado = ESTADO_READY;
    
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

void imprimir_estadisticas_job(t_contexto_planificador* ctx, t_pcb* pcb) {
    int64_t actual_time = temporal_gettime(pcb->times->tiempo_estado_anterior);
    log_info(ctx->logger, "--- ESTADÍSTICAS JOB %d ---", pcb->pid);
    log_info(ctx->logger, "Tiempo total de ejecucion: %ld ms", (long)actual_time);
    log_info(ctx->logger, "Tiempo acumulado espera en READY: %ld ms", (long)pcb->times->acumulado_espera_ready);
    log_info(ctx->logger, "Tiempo acumulado en NEW: %ld ms", (long)pcb->times->acumulado_espera_new);
    log_info(ctx->logger, "Tamaño reservado de memoria dinamica: %d bytes", pcb->tamanioMaxMemDinamica);
    log_info(ctx->logger, "Cant. llamadas al sistema (syscalls): %d", pcb->cantidadesDeDatos->cantLlamadasAlSistema);
    log_info(ctx->logger, "Cant. page faults: %d", pcb->cantidadesDeDatos->cantPagFault);
    log_info(ctx->logger, "Cant. transiciones READY => EXEC: %d", pcb->cantidadesDeDatos->cantTransicionesReadyToExec);
    log_info(ctx->logger, "----------------------------");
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

    // Avisar a la Placa sobre la creación del Job
    t_buffer* buf_placa = buffer_create();
    buffer_add_int(buf_placa, pid);
    buffer_add_string(buf_placa, path);
    enviar_paquete(ctx->socket_placa, CREAR_JOB, buf_placa); // NEED TO DEFINE CREAR_JOB in enum_general.h
    buffer_destroy(buf_placa);
    // Wait for Placa OK
    int op_placa = recibir_operacion(ctx->socket_placa);
    if (op_placa != HANDSHAKE_EXITOSO && op_placa != CHECKPOINT_OK) {
        log_error(ctx->logger, "Error al inicializar Job %d en Placa", pid);
        // Free pcb...
    }

    // Paso por NEW (Largo Plazo)
    pthread_mutex_lock(&ctx->m_new);
    list_add(ctx->cola_new, pcb);
    pthread_mutex_unlock(&ctx->m_new);

    log_info(ctx->logger, "## Se crea el proceso PID: %d en NEW", pcb->pid);

    // Notificar al hilo de largo plazo que hay un nuevo Job en NEW
    sem_post(&ctx->sem_new_jobs);
}

void procesar_llegada(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion){
  // switch (proceso->info_plani->estado_proceso_actual)
  // {
  //   case ESTADO_NEW:
  //   planificador_largo_plazo(proceso,ctx_comunicacion);
  //   break;

  //   case ESTADO_EXIT:
  //   planificador_largo_plazo(proceso,ctx_comunicacion);
  //   break;

  //   case ESTADO_READY:
  //   planificador_corto_plazo(proceso,ctx_comunicacion);
  //   break;
    
  // default:
  //   log_info(ctx_comunicacion->logger,"ESTADO DEL PROCESO DESCONOCIDO");
  //   break;
  // }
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

t_pcb* crear_pcb(t_contexto_planificador* ctx, int pid) {
    t_pcb* pcb = malloc(sizeof(t_pcb));
    if (pcb == NULL) {
        log_error(ctx->logger, "Error al asignar memoria para el PCB PID %d", pid);
        return NULL;
    }
    
    // Inicialización segura para los campos de Davi (info_plani, etc.)
    pcb->info_plani = malloc(sizeof(t_inf_planificacion));
    pcb->info_plani->id_proceso = pid;
    pcb->info_plani->estado_proceso_actual = ESTADO_NEW;
    pcb->info_plani->estado_proceso_anterior = SIN_ESTADO;
    pcb->info_plani->estimacion_proxima_rafaga = ctx->estimacion_inicial;
    
    pcb->times = malloc(sizeof(t_registroDeTiempo));
    pcb->times->tiempo_espera_en_ready = NULL;
    pcb->times->tiempo_en_ejecucion = NULL;
    // (Opcionalmente NULL inicializar el resto si se usan luego)
    pcb->times->tiempo_estado_anterior = NULL;
    pcb->times->tiempo_estado_actual = NULL;
    pcb->times->tiempo_espera_en_new = NULL;

    pcb->pid = pid;
    pcb->estado = ESTADO_NEW; 
    pcb->quantum = ctx->quantum;

    // Inicialización de registros en 0
    pcb->registros.PC = 0;
    pcb->registros.AX = 0;
    pcb->registros.BX = 0;
    pcb->registros.CX = 0;
    pcb->registros.DX = 0;
    pcb->registros.P0 = 0;
    pcb->registros.P1 = 0;
    pcb->registros.P2 = 0;
    pcb->registros.P3 = 0;
    pcb->registros.P4 = 0;
    pcb->registros.P5 = 0;
    pcb->registros.E1 = 0;
    pcb->registros.E2 = 0;
    pcb->registros.E3 = 0;

    return pcb;
}

int next_jid = 0;

