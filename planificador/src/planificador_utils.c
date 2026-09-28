#include "planificador_utils.h"
#include "colas_a_planificar.h"

typedef enum {
    FIFO,
    RR,
    HRRN,
    ALGORITMO_PLANIFICACION_DESCONOCIDO
} t_algoritmo;

static t_pcb* remover_de_cola_por_pid(t_list* cola, int pid);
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
    
    char* level_log = NULL; //cambio "INFO" por NULL;
    if (config_has_property(ctx->config, "LOG_LEVEL")) {
        level_log = config_get_string_value(ctx->config, "LOG_LEVEL");
    }
    ctx->logger = log_create("PLANIFICADOR.log", "PLANIFICADOR", 1, log_level_from_string(level_log));

    ctx->algoritmo_planificacion = config_get_string_value(ctx->config, "ALGORITMO_PLANIFICACION");
    ctx->quantum = config_get_int_value(ctx->config, "RR_QUANTUM");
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
    ctx->cola_exit = list_create();

    pthread_mutex_init(&ctx->m_new, NULL);
    pthread_mutex_init(&ctx->m_ready, NULL);
    pthread_mutex_init(&ctx->m_exec, NULL);
    pthread_mutex_init(&ctx->m_exit, NULL);

   pthread_cond_init(&ctx->cond_hilos_ready, NULL);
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
            
            // TODO: Buscar proceso en cola BLOCKED y mover a READY
            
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

// 
void ingresar_proceso_al_sistema(t_contexto_planificador* ctx, int pid) {
    t_pcb* pcb = crear_pcb(ctx, pid);
    if (pcb == NULL) return;

    // Paso por NEW (Largo Plazo)
    pthread_mutex_lock(&ctx->m_new);
    list_add(ctx->cola_new, pcb);
    pthread_mutex_unlock(&ctx->m_new);

    log_info(ctx->logger, "## Se crea el proceso PID: %d en NEW", pcb->pid);

    // Transición de NEW a READY
    pthread_mutex_lock(&ctx->m_new);
    list_remove_element(ctx->cola_new, pcb);
    pthread_mutex_unlock(&ctx->m_new);

    pcb->estado = ESTADO_READY;

    pthread_mutex_lock(&ctx->m_ready);
    list_add(ctx->cola_ready, pcb);
    
    // Despertamos al planificador de corto plazo
    pthread_cond_signal(&ctx->cond_hilos_ready);
    pthread_mutex_unlock(&ctx->m_ready);

    log_info(ctx->logger, "## Ingresa PCB PID %d a READY", pcb->pid);
}

// Algoritmo de Corto Plazo: FIFO / RR
static t_pcb* seleccionar_proximo_ejecutar(t_contexto_planificador* ctx) {
    pthread_mutex_lock(&ctx->m_ready);
    t_pcb* pcb = list_remove(ctx->cola_ready, 0); // Tanto FIFO como RR toman el primero
    pthread_mutex_unlock(&ctx->m_ready);
    return pcb;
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

// Hilo Planificador de Corto Plazo
static void* hilo_corto_plazo(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;

    while (1) {
        pthread_mutex_lock(&ctx->m_ready);

        // Esperar mientras la cola de READY esté vacía
        while (list_is_empty(ctx->cola_ready)) {
            pthread_cond_wait(&ctx->cond_hilos_ready, &ctx->m_ready);
        }

        int core_id = obtener_core_libre(ctx);
        if (core_id == -1) {
            // Si no hay cores disponibles, liberamos la cola y esperamos un momento
            pthread_mutex_unlock(&ctx->m_ready);
            usleep(50000);
            continue;
        }

        // Extraemos el primer elemento de la cola
        t_pcb* pcb = list_remove(ctx->cola_ready, 0);
        pthread_mutex_unlock(&ctx->m_ready);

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
    }
    return NULL;
}

void iniciar_hilos_planificadores(t_contexto_planificador* ctx) {
    pthread_t thread_cp;
    pthread_create(&thread_cp, NULL, hilo_corto_plazo, ctx);
    pthread_detach(thread_cp);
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
            pthread_mutex_unlock(&ctx->m_cores);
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
            pthread_mutex_unlock(&ctx->m_cores);
            liberarSocket(socket_cliente);
            break;
        }

        switch (op_code) {
            case FIN_QUANTUM: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);

                log_info(ctx->logger, "## Desalojo de PCB PID %d por Fin de Quantum en CORE %d", pid, core_id);


                // Remover de cola EXEC y pasarlo a READY
                pthread_mutex_lock(&ctx->m_exec);
                t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
                pthread_mutex_unlock(&ctx->m_exec);

                if (pcb != NULL) {

                    
                    pcb->registros.PC = buffer_read_int(r);
                    pcb->registros.P0 = buffer_read_int(r);
                    pcb->registros.P1 = buffer_read_int(r);
                    pcb->registros.P2 = buffer_read_int(r);
                    pcb->registros.P3 = buffer_read_int(r);
                    pcb->registros.P4 = buffer_read_int(r);
                    pcb->registros.P5 = buffer_read_int(r);
                    pcb->registros.AX = buffer_read_int(r);
                    pcb->registros.BX = buffer_read_int(r);
                    pcb->registros.CX = buffer_read_int(r);
                    pcb->registros.DX = buffer_read_int(r);
                    pcb->registros.E1 = buffer_read_int(r);
                    pcb->registros.E2 = buffer_read_int(r);
                    pcb->registros.E3 = buffer_read_int(r);

                    pcb->estado = ESTADO_READY;
                    pthread_mutex_lock(&ctx->m_ready);
                    list_add(ctx->cola_ready, pcb);
                    pthread_cond_signal(&ctx->cond_hilos_ready);
                    pthread_mutex_unlock(&ctx->m_ready);
        
                    log_info(ctx->logger, "## Ingresa PCB PID %d a READY", pcb->pid);
                }


                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                pthread_mutex_unlock(&ctx->m_cores);

                
                break;
            }
            case FIN_PROCESO: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);

                log_info(ctx->logger, "## PCB PID %d finalizó su ejecución en CORE %d", pid, core_id);
                
                //  Quitar de EXEC y mover a EXIT
                    pthread_mutex_lock(&ctx->m_exec);
                    t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
                    pthread_mutex_unlock(&ctx->m_exec);        

                if (pcb != NULL) {


                    pcb->registros.PC = buffer_read_int(r);
                    pcb->registros.P0 = buffer_read_int(r);
                    pcb->registros.P1 = buffer_read_int(r);
                    pcb->registros.P2 = buffer_read_int(r);
                    pcb->registros.P3 = buffer_read_int(r);
                    pcb->registros.P4 = buffer_read_int(r);
                    pcb->registros.P5 = buffer_read_int(r);
                    pcb->registros.AX = buffer_read_int(r);
                    pcb->registros.BX = buffer_read_int(r);
                    pcb->registros.CX = buffer_read_int(r);
                    pcb->registros.DX = buffer_read_int(r);
                    pcb->registros.E1 = buffer_read_int(r);
                    pcb->registros.E2 = buffer_read_int(r);
                    pcb->registros.E3 = buffer_read_int(r);


                    pcb->estado = ESTADO_EXIT;
                    pthread_mutex_lock(&ctx->m_exit);
                    list_add(ctx->cola_exit, pcb);
                    pthread_mutex_unlock(&ctx->m_exit);

                log_info(ctx->logger, "## Finaliza el proceso PID: %d (Pasa a EXIT)", pcb->pid);
                    }

                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                pthread_mutex_unlock(&ctx->m_cores);
                break;
            }
            default:
                break;
        }
    }
    return NULL;
}

void iniciar_servidor_planificador(t_contexto_planificador* ctx) {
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
void planificador_largo_plazo(t_pcb* pcb, t_contexto_planificador* ctx_comunicacion){
  // int estado_auxiliar;
  // if(queue_is_empty(cola_ready)&&queue_is_empty(cola_block)){
  //   pcb->info_plani->estado_proceso_anterior = pcb->info_plani->estado_proceso_actual;
  //   pcb->info_plani->estado_proceso_actual = ESTADO_READY;
  // }else if(pcb->info_plani->estado_proceso_actual == ESTADO_EXEC){
  //   t_buffer* buffer = NULL;
  //   buffer_add_int(buffer,pcb->info_plani->id_proceso); 
  //   enviar_paquete(ctx_comunicacion->socket_placa,FINALIZAR_JOB,buffer);
  //   pcb->info_plani->estado_proceso_anterior = pcb->info_plani->estado_proceso_actual;
  //   pcb->info_plani->estado_proceso_actual = ESTADO_EXIT;
  // }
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
