#include "planificador_utils.h"
#include "colas_a_planificar.h"
#include <commons/string.h>

typedef enum {
    FIFO,
    RR,
    HRRN,
    ALGORITMO_PLANIFICACION_DESCONOCIDO
} t_algoritmo;

static t_pcb* remover_de_cola_por_pid(t_list* cola, int pid);
static void incrementar_syscall(t_contexto_planificador* ctx, int pid);
static void incrementar_alloc(t_contexto_planificador* ctx, int pid, int tamanio);
void imprimir_estadisticas_job(t_contexto_planificador* ctx, t_pcb* pcb);
static void* atender_cliente(void* arg);
void planificador_largo_plazo(t_pcb* pcb, t_contexto_planificador* ctx_comunicacion);
void planificador_corto_plazo(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion);
int obtener_codigo_de_algoritmo(char* tipo_algoritmo);
void planificar_segun_fifo(t_contexto_planificador* ctx);

static void validar_y_cargar_configuracion(t_contexto_planificador* ctx, char* config_path) {
    ctx->config = config_create(config_path);
    if (ctx->config == NULL) {
        printf("Error: No se encontró archivo de configuración.\n");
        exit(EXIT_FAILURE);
    }
    
    char* level_log = "INFO";
    if (config_has_property(ctx->config, "LOG_LEVEL")) {
        level_log = config_get_string_value(ctx->config, "LOG_LEVEL");
    }
    ctx->logger = log_create("PLANIFICADOR.log", "PLANIFICADOR", 1, log_level_from_string(level_log));

    if (!config_has_property(ctx->config, "ALGORITMO_PLANIFICACION") ||
        !config_has_property(ctx->config, "RR_QUANTUM") ||
        !config_has_property(ctx->config, "HRRN_ALFA") ||
        !config_has_property(ctx->config, "ESTIMACION_INICIAL") ||
        !config_has_property(ctx->config, "GRADO_MULTIPROGRAMACION") ||
        !config_has_property(ctx->config, "IP_PLACA") ||
        !config_has_property(ctx->config, "PUERTO_PLACA") ||
        !config_has_property(ctx->config, "IP_STORAGE") ||
        !config_has_property(ctx->config, "PUERTO_STORAGE") ||
        !config_has_property(ctx->config, "PATH_DATOS") ||
        !config_has_property(ctx->config, "RETARDO_LOADER") ||
        !config_has_property(ctx->config, "PATH_REPORTES") ||
        !config_has_property(ctx->config, "PUERTO_ESCUCHA")) {
        
        log_error(ctx->logger, "Error: Faltan claves criticas en el archivo de configuracion del Planificador.");
        log_destroy(ctx->logger);
        config_destroy(ctx->config);
        exit(EXIT_FAILURE);
    }

    ctx->algoritmo_planificacion = config_get_string_value(ctx->config, "ALGORITMO_PLANIFICACION");
    ctx->quantum = config_get_int_value(ctx->config, "RR_QUANTUM");
    ctx->hrrn_alfa = config_get_double_value(ctx->config, "HRRN_ALFA");
    ctx->estimacion_inicial = config_get_double_value(ctx->config, "ESTIMACION_INICIAL");
    ctx->grado_multiprogramacion = config_get_int_value(ctx->config, "GRADO_MULTIPROGRAMACION");
}

void inicializar_entorno_planificador(t_contexto_planificador* ctx, char* config_path) {
    validar_y_cargar_configuracion(ctx, config_path);

    for (int i = 0; i < 10; i++) {
        ctx->socket_cores[i] = -1;
        ctx->core_libre[i] = true;
    }
    pthread_mutex_init(&ctx->m_cores, NULL);

    ctx->cola_new = list_create();
    ctx->cola_ready = list_create();
    ctx->cola_exec = list_create();
    ctx->cola_blocked = list_create();
    ctx->cola_exit = list_create();

    pthread_mutex_init(&ctx->m_new, NULL);
    pthread_mutex_init(&ctx->m_ready, NULL);
    pthread_mutex_init(&ctx->m_exec, NULL);
    pthread_mutex_init(&ctx->m_blocked, NULL);
    pthread_mutex_init(&ctx->m_exit, NULL);
    pthread_mutex_init(&ctx->m_cores, NULL);
    pthread_mutex_init(&ctx->m_placa_sync, NULL);
    pthread_mutex_init(&ctx->m_storage_sync, NULL);

   pthread_cond_init(&ctx->cond_hilos_ready, NULL);
   sem_init(&ctx->sem_cores_libres, 0, 0);
   sem_init(&ctx->sem_multiprogramacion, 0, ctx->grado_multiprogramacion);
   sem_init(&ctx->sem_new_jobs, 0, 0);

   ctx->cola_loader = list_create();
   ctx->cola_labeler = list_create();
   ctx->cola_logger = list_create();
   pthread_mutex_init(&ctx->m_loader, NULL);
   pthread_mutex_init(&ctx->m_labeler, NULL);
   pthread_mutex_init(&ctx->m_logger, NULL);
   sem_init(&ctx->sem_loader, 0, 0);
   sem_init(&ctx->sem_labeler, 0, 0);
   sem_init(&ctx->sem_logger, 0, 0);
}

void conectar_con_servidores(t_contexto_planificador* ctx) {
    char* ip_placa = config_get_string_value(ctx->config, "IP_PLACA");
    char* puerto_placa = config_get_string_value(ctx->config, "PUERTO_PLACA");
    char* ip_storage = config_get_string_value(ctx->config, "IP_STORAGE");
    char* puerto_storage = config_get_string_value(ctx->config, "PUERTO_STORAGE");

    ctx->socket_placa = conectar(ip_placa, puerto_placa);
    if (ctx->socket_placa != -1) {
        int resp = realizar_handshake(ctx->socket_placa, PLANIFICADOR, 0);
        atender_respuesta_handshake(resp, ctx->logger, "PLACA");
    }

    ctx->socket_storage = conectar(ip_storage, puerto_storage);
    if (ctx->socket_storage != -1) {
        int resp = realizar_handshake(ctx->socket_storage, PLANIFICADOR, 0);
        atender_respuesta_handshake(resp, ctx->logger, "STORAGE");
    }
}

static void* hilo_escuchar_placa(void* arg) {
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

void prepararConfiguraciones(t_contexto_planificador* ctx, int argc,char* config_path){
  if (argc < 2) return;
  inicializar_entorno_planificador(ctx,config_path);
  conectar_con_servidores(ctx);
  
  pthread_t thread_placa;
  pthread_create(&thread_placa, NULL, hilo_escuchar_placa, ctx);
  pthread_detach(thread_placa);
}

// Función eliminada por codigo de prueba de Davi malformado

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

// 
static int next_jid = 0;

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

// Algoritmo de Corto Plazo: HRRN / FIFO / RR
static t_pcb* seleccionar_proximo_ejecutar_unlocked(t_contexto_planificador* ctx) {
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

static int obtener_core_libre(t_contexto_planificador* ctx) {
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
typedef struct {
    t_contexto_planificador* ctx;
    t_pcb* pcb;
    int operacion;
    char* param;
    t_list* fisicas;
} t_syscall_args;

static void* hilo_servicio_loader(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;
    char* path_datos = config_get_string_value(ctx->config, "PATH_DATOS");
    int retardo_loader = config_get_int_value(ctx->config, "RETARDO_LOADER");

    while (1) {
        sem_wait(&ctx->sem_loader);
        
        pthread_mutex_lock(&ctx->m_loader);
        t_syscall_args* args = list_remove(ctx->cola_loader, 0);
        pthread_mutex_unlock(&ctx->m_loader);
        
        if (args) {
            log_info(ctx->logger, "## JID: %d - Ejecutando LOAD_BATCH (%s)", args->pcb->pid, args->param);
            
            char full_path[512];
            snprintf(full_path, sizeof(full_path), "%s/%s", path_datos, args->param);
            
            usleep(retardo_loader * 1000);
            
            FILE* f = fopen(full_path, "r");
            if (f) {
                int size_total = 0;
                for (int i=0; i<list_size(args->fisicas); i++) {
                    t_traduccion_fisica* tf = list_get(args->fisicas, i);
                    size_total += tf->tam_a_leer;
                }
                
                void* buffer = malloc(size_total);
                memset(buffer, 0, size_total);
                fread(buffer, 1, size_total, f);
                fclose(f);
                
                pthread_mutex_lock(&ctx->m_placa_sync);
                t_buffer* buf = buffer_create();
                buffer_add_int(buf, args->pcb->pid);
                buffer_add_int(buf, list_size(args->fisicas));
                
                int offset = 0;
                for (int i=0; i<list_size(args->fisicas); i++) {
                    t_traduccion_fisica* tf = list_get(args->fisicas, i);
                    buffer_add_int(buf, tf->dir_fisica);
                    buffer_add_int(buf, tf->tam_a_leer);
                    buffer_add_stream(buf, buffer + offset, tf->tam_a_leer);
                    offset += tf->tam_a_leer;
                }
                
                enviar_paquete(ctx->socket_placa, ESCRIBIR_MEMORIA, buf);
                buffer_destroy(buf);
                
                (void)recibir_operacion(ctx->socket_placa);
                t_buffer* resp = recibir_buffer(ctx->socket_placa);
                buffer_destroy(resp);
                pthread_mutex_unlock(&ctx->m_placa_sync);
                
                free(buffer);
            } else {
                log_error(ctx->logger, "No se pudo abrir el archivo %s", full_path);
            }
            
            // Enviar deslockeo a Placa
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf_deslock = buffer_create();
            buffer_add_int(buf_deslock, args->pcb->pid);
            enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
            buffer_destroy(buf_deslock);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            
            pthread_mutex_lock(&ctx->m_blocked);
            list_remove_element(ctx->cola_blocked, args->pcb);
            pthread_mutex_unlock(&ctx->m_blocked);

            encolar_en_ready(ctx, args->pcb);
            log_info(ctx->logger, "## Ingresa PCB PID %d a READY (Post LOAD_BATCH)", args->pcb->pid);

            free(args->param);
            list_destroy_and_destroy_elements(args->fisicas, free);
            free(args);
        }
    }
    return NULL;
}

static void* hilo_servicio_labeler(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;

    while (1) {
        sem_wait(&ctx->sem_labeler);
        
        pthread_mutex_lock(&ctx->m_labeler);
        t_syscall_args* args = list_remove(ctx->cola_labeler, 0);
        pthread_mutex_unlock(&ctx->m_labeler);
        
        if (args) {
            log_info(ctx->logger, "## JID: %d - Ejecutando LABEL", args->pcb->pid);
            
            int size_total = 0;
            for (int i=0; i<list_size(args->fisicas); i++) {
                t_traduccion_fisica* tf = list_get(args->fisicas, i);
                size_total += tf->tam_a_leer;
            }
            
            printf("\n## JID: %d - Ingrese %d caracteres: ", args->pcb->pid, size_total);
            char* input = malloc(size_total + 256);
            if (fgets(input, size_total + 256, stdin)) {
                input[strcspn(input, "\n")] = 0;
            }
            
            // Pad or truncate
            void* buffer = malloc(size_total);
            memset(buffer, 0, size_total);
            int copy_len = strlen(input);
            if (copy_len > size_total) copy_len = size_total;
            memcpy(buffer, input, copy_len);
            free(input);
            
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf = buffer_create();
            buffer_add_int(buf, args->pcb->pid);
            buffer_add_int(buf, list_size(args->fisicas));
            
            int offset = 0;
            for (int i=0; i<list_size(args->fisicas); i++) {
                t_traduccion_fisica* tf = list_get(args->fisicas, i);
                buffer_add_int(buf, tf->dir_fisica);
                buffer_add_int(buf, tf->tam_a_leer);
                buffer_add_stream(buf, buffer + offset, tf->tam_a_leer);
                offset += tf->tam_a_leer;
            }
            
            enviar_paquete(ctx->socket_placa, ESCRIBIR_MEMORIA, buf);
            buffer_destroy(buf);
            
            (void)recibir_operacion(ctx->socket_placa);
            t_buffer* resp = recibir_buffer(ctx->socket_placa);
            buffer_destroy(resp);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            
            free(buffer);
            
            // Enviar deslockeo a Placa
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf_deslock = buffer_create();
            buffer_add_int(buf_deslock, args->pcb->pid);
            enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
            buffer_destroy(buf_deslock);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            
            pthread_mutex_lock(&ctx->m_blocked);
            list_remove_element(ctx->cola_blocked, args->pcb);
            pthread_mutex_unlock(&ctx->m_blocked);

            encolar_en_ready(ctx, args->pcb);
            log_info(ctx->logger, "## Ingresa PCB PID %d a READY (Post LABEL)", args->pcb->pid);

            free(args->param);
            list_destroy_and_destroy_elements(args->fisicas, free);
            free(args);
        }
    }
    return NULL;
}

static void* hilo_servicio_logger(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;
    char* path_reportes = config_get_string_value(ctx->config, "PATH_REPORTES");

    while (1) {
        sem_wait(&ctx->sem_logger);
        
        pthread_mutex_lock(&ctx->m_logger);
        t_syscall_args* args = list_remove(ctx->cola_logger, 0);
        pthread_mutex_unlock(&ctx->m_logger);
        
        if (args) {
            log_info(ctx->logger, "## JID: %d - Ejecutando REPORT", args->pcb->pid);
            
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf = buffer_create();
            buffer_add_int(buf, args->pcb->pid);
            buffer_add_int(buf, list_size(args->fisicas));
            for (int i=0; i<list_size(args->fisicas); i++) {
                t_traduccion_fisica* tf = list_get(args->fisicas, i);
                buffer_add_int(buf, tf->dir_fisica);
                buffer_add_int(buf, tf->tam_a_leer);
            }
            
            enviar_paquete(ctx->socket_placa, LEER_MEMORIA, buf);
            buffer_destroy(buf);
            
            (void)recibir_operacion(ctx->socket_placa);
            t_buffer* resp = recibir_buffer(ctx->socket_placa);
            t_buffer_reader* r = buffer_reader_create(resp);
            int total_leido = buffer_read_int(r);
            void* datos = buffer_read_stream(r, total_leido);
            buffer_reader_destroy(r);
            buffer_destroy(resp);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            
            FILE* f = fopen(path_reportes, "a");
            if (f) {
                fprintf(f, "## JID: %d - ", args->pcb->pid);
                unsigned char* ptr = (unsigned char*)datos;
                for (int i=0; i<total_leido; i++) {
                    fprintf(f, "%02X ", ptr[i]);
                }
                fprintf(f, "\n");
                fclose(f);
            } else {
                log_error(ctx->logger, "No se pudo abrir el archivo %s", path_reportes);
            }
            free(datos);
            
            // Enviar deslockeo a Placa
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf_deslock = buffer_create();
            buffer_add_int(buf_deslock, args->pcb->pid);
            enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
            buffer_destroy(buf_deslock);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            
            pthread_mutex_lock(&ctx->m_blocked);
            list_remove_element(ctx->cola_blocked, args->pcb);
            pthread_mutex_unlock(&ctx->m_blocked);

            encolar_en_ready(ctx, args->pcb);
            log_info(ctx->logger, "## Ingresa PCB PID %d a READY (Post REPORT)", args->pcb->pid);

            free(args->param);
            list_destroy_and_destroy_elements(args->fisicas, free);
            free(args);
        }
    }
    return NULL;
}

static void* hilo_manejo_checkpoint(void* arg) {
    t_syscall_args* args = (t_syscall_args*)arg;
    t_contexto_planificador* ctx = args->ctx;
    t_pcb* pcb = args->pcb;

    if (args->operacion == SYSCALL_SAVE_CHECKPOINT) {
        log_info(ctx->logger, "## JID: %d - Ejecutando SAVE_CHECKPOINT (%s)", pcb->pid, args->param);
        usleep(500000);
        log_info(ctx->logger, "Storage Desactivado - Operacion SAVE_CHECKPOINT mockeada");
    } else if (args->operacion == SYSCALL_LOAD_CHECKPOINT) {
        log_info(ctx->logger, "## JID: %d - Ejecutando LOAD_CHECKPOINT (%s)", pcb->pid, args->param);
        usleep(500000);
        log_info(ctx->logger, "Storage Desactivado - Operacion LOAD_CHECKPOINT mockeada");
    } else if (args->operacion == SYSCALL_DELETE_CHECKPOINT) {
        log_info(ctx->logger, "## JID: %d - Ejecutando DELETE_CHECKPOINT (%s)", pcb->pid, args->param);
        usleep(500000);
        log_info(ctx->logger, "Storage Desactivado - Operacion DELETE_CHECKPOINT mockeada");
    }

    // Enviar deslockeo a Placa
    pthread_mutex_lock(&ctx->m_placa_sync);
    t_buffer* buf_deslock = buffer_create();
    buffer_add_int(buf_deslock, pcb->pid);
    enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
    buffer_destroy(buf_deslock);
    pthread_mutex_unlock(&ctx->m_placa_sync);

    pthread_mutex_lock(&ctx->m_blocked);
    list_remove_element(ctx->cola_blocked, pcb);
    pthread_mutex_unlock(&ctx->m_blocked);

    encolar_en_ready(ctx, pcb);
    log_info(ctx->logger, "## Ingresa PCB PID %d a READY (Post Checkpoint)", pcb->pid);

    free(args->param);
    list_destroy_and_destroy_elements(args->fisicas, free);
    free(args);
    return NULL;
}

typedef struct {
    t_contexto_planificador* ctx;
    int core_id;
    int pid;
} t_argumentos_quantum;

static void* hilo_timer_quantum(void* arg) {
    t_argumentos_quantum* args = (t_argumentos_quantum*)arg;
    t_contexto_planificador* ctx = args->ctx;
    int core_id = args->core_id;
    int pid = args->pid;
    free(args);

    usleep(ctx->quantum * 1000); // Wait quantum

    pthread_mutex_lock(&ctx->m_cores);
    if (!ctx->core_libre[core_id] && ctx->core_pid[core_id] == pid) {
        log_info(ctx->logger, "Enviando FIN_QUANTUM a Core %d (PID %d)", core_id, pid);
        enviar_codigo(ctx->socket_cores[core_id], FIN_QUANTUM);
    }
    pthread_mutex_unlock(&ctx->m_cores);
    return NULL;
}

// Hilo Planificador de Corto Plazo
static void* hilo_corto_plazo(void* arg) {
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

void iniciar_hilos_planificadores(t_contexto_planificador* ctx) {
    pthread_t thread_cp, thread_lp;
    pthread_create(&thread_cp, NULL, hilo_corto_plazo, ctx);
    pthread_detach(thread_cp);
    pthread_create(&thread_lp, NULL, hilo_largo_plazo, ctx);
    pthread_detach(thread_lp);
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

static void* atender_cliente(void* arg) {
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
            case FIN_QUANTUM: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                // Leemos los registros antes de destruir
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

                log_info(ctx->logger, "## Desalojo de PCB PID %d por Fin de Quantum en CORE %d", pid, core_id);

                // Remover de cola EXEC y pasarlo a READY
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

                    pcb->estado = ESTADO_READY;
                    encolar_en_ready(ctx, pcb);
        
                    log_info(ctx->logger, "## Ingresa PCB PID %d a READY", pcb->pid);
                }


                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                ctx->core_pid[core_id] = -1;
                pthread_mutex_unlock(&ctx->m_cores);
                sem_post(&ctx->sem_cores_libres);

                
                break;
            }
            case FIN_PROCESO: {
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

                log_info(ctx->logger, "## PCB PID %d finalizó su ejecución en CORE %d", pid, core_id);
                
                //  Quitar de EXEC y mover a EXIT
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


                    pcb->estado = ESTADO_EXIT;
                    pthread_mutex_lock(&ctx->m_exit);
                    list_add(ctx->cola_exit, pcb);
                    pthread_mutex_unlock(&ctx->m_exit);
                    
                    imprimir_estadisticas_job(ctx, pcb);

                log_info(ctx->logger, "## Finaliza el proceso PID: %d (Pasa a EXIT)", pcb->pid);
                
                // Notificar a placa para liberar memoria
                t_buffer* buf_placa = buffer_create();
                buffer_add_int(buf_placa, pcb->pid);
                enviar_paquete(ctx->socket_placa, FINALIZAR_JOB, buf_placa);
                buffer_destroy(buf_placa);

                // Permitir que otro job pase de NEW a READY
                sem_post(&ctx->sem_multiprogramacion);
                    }

                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                ctx->core_pid[core_id] = -1;
                pthread_mutex_unlock(&ctx->m_cores);
                sem_post(&ctx->sem_cores_libres);
                break;
            }
            case PAGE_FAULT: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                int pagina_fault = buffer_read_int(r);
                
                // Leemos los registros (simil FIN_QUANTUM)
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
                    
                    pcb->estado = ESTADO_BLOCKED;
                    
                    pthread_mutex_lock(&ctx->m_blocked);
                    list_add(ctx->cola_blocked, pcb);
                    pthread_mutex_unlock(&ctx->m_blocked);
                    
                    // Enviar resolver a Placa
                    t_buffer* b_placa = buffer_create();
                    buffer_add_int(b_placa, pid);
                    buffer_add_int(b_placa, pagina_fault);
                    enviar_paquete(ctx->socket_placa, RESOLVER_PAGE_FAULT, b_placa);
                    buffer_destroy(b_placa);
                }
                
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                ctx->core_pid[core_id] = -1;
                pthread_mutex_unlock(&ctx->m_cores);
                sem_post(&ctx->sem_cores_libres);
                break;
            }
            case SYSCALL_LOAD_BATCH:
            case SYSCALL_LABEL:
            case SYSCALL_REPORT:
            case SYSCALL_SAVE_CHECKPOINT:
            case SYSCALL_LOAD_CHECKPOINT:
            case SYSCALL_DELETE_CHECKPOINT: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                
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
                    
                    pcb->estado = ESTADO_BLOCKED;
                    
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
                
                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                ctx->core_pid[core_id] = -1;
                pthread_mutex_unlock(&ctx->m_cores);
                sem_post(&ctx->sem_cores_libres);
                break;
            }
            case SYSCALL_INIT_JOB: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                char* path = buffer_read_string(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);
                
                log_info(ctx->logger, "## Solicitud de INIT_JOB recibida. Archivo: %s", path);
                
                // Enviar OK al core
                enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);

                // Ingresar proceso al sistema
                ingresar_proceso_al_sistema(ctx, path);
                
                free(path);
                break;
            }
            case SYSCALL_ALLOC: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                int tamanio = buffer_read_int(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);
                
                incrementar_syscall(ctx, pid);
                incrementar_alloc(ctx, pid, tamanio);
                
                log_info(ctx->logger, "## Solicitud de ALLOC recibida. PID: %d, Tamaño: %d", pid, tamanio);
                
                // Sync con Placa
                pthread_mutex_lock(&ctx->m_placa_sync);
                t_buffer* buf_placa = buffer_create();
                buffer_add_int(buf_placa, pid);
                buffer_add_int(buf_placa, tamanio);
                enviar_paquete(ctx->socket_placa, ASIGNAR_ESPACIO, buf_placa);
                buffer_destroy(buf_placa);
                
                int op_placa = recibir_operacion(ctx->socket_placa);
                if (op_placa == HANDSHAKE_EXITOSO) { 
                    t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
                    t_buffer_reader* rp = buffer_reader_create(buf_resp_placa);
                    int dir_logica = buffer_read_int(rp);
                    buffer_reader_destroy(rp);
                    buffer_destroy(buf_resp_placa);
                    pthread_mutex_unlock(&ctx->m_placa_sync);
                    
                    enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
                    t_buffer* buf_resp_core = buffer_create();
                    buffer_add_int(buf_resp_core, dir_logica);
                    enviar_paquete(socket_cliente, ASIGNAR_ESPACIO, buf_resp_core); 
                    buffer_destroy(buf_resp_core);
                } else {
                    t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
                    buffer_destroy(buf_resp_placa); 
                    pthread_mutex_unlock(&ctx->m_placa_sync);
                    
                    enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
                }
                break;
            }
            case SYSCALL_FREE: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                int dir_logica = buffer_read_int(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);
                
                incrementar_syscall(ctx, pid);
                
                log_info(ctx->logger, "## Solicitud de FREE recibida. PID: %d, Dir Logica: %d", pid, dir_logica);
                
                // Sync con Placa
                pthread_mutex_lock(&ctx->m_placa_sync);
                t_buffer* buf_placa = buffer_create();
                buffer_add_int(buf_placa, pid);
                buffer_add_int(buf_placa, dir_logica);
                enviar_paquete(ctx->socket_placa, LIBERAR_ESPACIO, buf_placa);
                buffer_destroy(buf_placa);
                
                (void)recibir_operacion(ctx->socket_placa);
                t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
                buffer_destroy(buf_resp_placa);
                pthread_mutex_unlock(&ctx->m_placa_sync);
                
                enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
                t_buffer* buf_resp_core = buffer_create();
                enviar_paquete(socket_cliente, LIBERAR_ESPACIO, buf_resp_core);
                buffer_destroy(buf_resp_core);
                
                break;
            }
            default:
                break;
        }
    }
    return NULL;
}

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


void iniciar_proceso_0(t_contexto_planificador* ctx, char* path_codigo){
  iniciar_planificacion(ctx, path_codigo);
  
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

static t_pcb* remover_de_cola_por_pid(t_list* cola, int pid) {
    for (int i = 0; i < list_size(cola); i++) {
        t_pcb* pcb = list_get(cola, i);
        if (pcb->pid == pid) {
            return list_remove(cola, i);
        }
    }
    return NULL;
}

static t_pcb* buscar_pcb_en_cola(t_list* cola, int pid) {
    for (int i = 0; i < list_size(cola); i++) {
        t_pcb* pcb = list_get(cola, i);
        if (pcb->pid == pid) return pcb;
    }
    return NULL;
}

static void incrementar_syscall(t_contexto_planificador* ctx, int pid) {
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = buscar_pcb_en_cola(ctx->cola_exec, pid);
    if (pcb != NULL) {
        pcb->cantidadesDeDatos->cantLlamadasAlSistema++;
    }
    pthread_mutex_unlock(&ctx->m_exec);
}

static void incrementar_alloc(t_contexto_planificador* ctx, int pid, int tamanio) {
    pthread_mutex_lock(&ctx->m_exec);
    t_pcb* pcb = buscar_pcb_en_cola(ctx->cola_exec, pid);
    if (pcb != NULL) {
        pcb->tamanioMaxMemDinamica += tamanio;
    }
    pthread_mutex_unlock(&ctx->m_exec);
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
int obtener_codigo_de_algoritmo(char* tipo_algoritmo){
  if(strcasecmp(tipo_algoritmo,"FIFO")==0) return FIFO;
  else if(strcasecmp(tipo_algoritmo,"RR")==0) return RR;
  else if(strcasecmp(tipo_algoritmo,"HRRN")==0) return HRRN;
  else return ALGORITMO_PLANIFICACION_DESCONOCIDO;
}

void iniciar_planificacion(t_contexto_planificador* ctx, char*path_codigo){
  iniciar_comunicacion_con_placa(ctx, 0, path_codigo);
  iniciar_comunicacion_con_core(ctx);
}

void comunicar_a_Core_proceso_inicial(t_pcb_core proceso,t_contexto_planificador* ctx_comunicacion){
  t_buffer* buffer = buffer_create();
  buffer_add(buffer,&proceso,sizeof(t_pcb_core));
  enviar_paquete(ctx_comunicacion->socket_cores[0],ATENDER_PROCESO,buffer);
}

// int core_disponible(t_contexto_planificador* ctx_comunicacion){
//   for(int i=0;i<10;i++){
//     enviar_codigo(ctx_comunicacion->socket_cores[i],CONSULTA_CPU_LIBRE);
//     if(recibir_operacion())
//   }
// }
