#include "planificador_utils.h"
#include "colas_a_planificar.h"

static void validar_y_cargar_configuracion(t_contexto_comunicacion* ctx, char* config_path) {
    ctx->config = config_create(config_path);
    if (ctx->config == NULL) {
        printf("Error: No se encontro el archivo de configuracion.\n");
        exit(EXIT_FAILURE);
    }
    
    char* level_log = NULL; //cambio "INFO" por NULL;
    if (config_has_property(ctx->config, "LOG_LEVEL")) {
        level_log = config_get_string_value(ctx->config, "LOG_LEVEL");
    }
    ctx->logger = log_create("PLANIFICADOR.log", "PLANIFICADOR", 1, log_level_from_string(level_log));

    if (!config_has_property(ctx->config, "PUERTO_ESCUCHA") || 
        !config_has_property(ctx->config, "IP_PLACA") || 
        !config_has_property(ctx->config, "PUERTO_PLACA") || 
        !config_has_property(ctx->config, "IP_STORAGE") || 
        !config_has_property(ctx->config, "PUERTO_STORAGE")) {
        log_error(ctx->logger, "Error: Faltan claves criticas en el archivo de configuracion.");
        exit(EXIT_FAILURE);
    }
}

void inicializar_entorno_planificador(t_contexto_comunicacion* ctx, char* config_path) {
    ctx->socket_cores = list_create();
    validar_y_cargar_configuracion(ctx, config_path);
}

void conectar_con_servidores(t_contexto_comunicacion* ctx) {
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

void prepararConfiguraciones(t_contexto_comunicacion* ctx, int argc,char* config_path){
  if (argc < 2) return EXIT_FAILURE;
  inicializar_entorno_planificador(ctx,config_path);
  conectar_con_servidores(ctx);
}

static void procesar_mensaje_core(t_contexto_comunicacion* ctx, int socket_cliente, int core_id) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    
    char* mensaje = buffer_read_string(reader);
    log_info(ctx->logger, "CORE %d DICE: %s", core_id, mensaje);
    free(mensaje);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);

    // Ciclo 2: Enviar a Storage
    t_buffer* buf_storage = buffer_create();
    buffer_add_string(buf_storage, "MENSAJE A STORAGE");
    enviar_paquete(ctx->socket_storage, MENSAJE, buf_storage);
    log_info(ctx->logger, "Mensaje enviado a Storage");

    // Ciclo 3: Esperar respuesta de Storage
    int op_storage = recibir_operacion(ctx->socket_storage);
    if (op_storage == MENSAJE) {
        t_buffer* buf_resp = recibir_buffer(ctx->socket_storage);
        t_buffer_reader* r_resp = buffer_reader_create(buf_resp);
        char* resp_str = buffer_read_string(r_resp);
        log_info(ctx->logger, "STORAGE DICE: %s", resp_str);
        free(resp_str);
        buffer_reader_destroy(r_resp);
        buffer_destroy(buf_resp);

        // Ciclo 4: Enviar a Placa
        t_buffer* buf_placa = buffer_create();
        buffer_add_string(buf_placa, "MENSAJE A PLACA");
        enviar_paquete(ctx->socket_placa, MENSAJE, buf_placa);
        log_info(ctx->logger, "Mensaje enviado a Placa");
    }
}

static void* atender_cliente(void* arg) {
    t_hilo_cliente* hilo_info = (t_hilo_cliente*)arg;
    t_contexto_comunicacion* ctx = hilo_info->ctx;
    int socket_cliente = hilo_info->socket_cliente;
    free(hilo_info);

    int modulo_id, core_id;
    if (recibir_handshake(socket_cliente, &modulo_id, &core_id)) {
        if (modulo_id == CORE) {
            enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
            log_info(ctx->logger, "## Módulo: CORE %d conectado", core_id);
            list_add_in_index(ctx->socket_cores,core_id,socket_cliente);
            //ctx->socket_cores[core_id] = socket_cliente;
        } else {
            enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
            log_error(ctx->logger, "## Handshake rechazado: modulo inesperado");
            liberarSocket(socket_cliente);
            return NULL;
        }
    } else {
        log_error(ctx->logger, "## Error al recibir handshake del cliente");
        liberarSocket(socket_cliente);
        return NULL;
    }

    while (1) {
        int op_code = recibir_operacion(socket_cliente);
        if (op_code <= 0) {
            log_info(ctx->logger, "## Desconexion de CORE %d", core_id);
            liberarSocket(socket_cliente);
            ctx->socket_cores[core_id] = -1;
            break;
        }

        switch (op_code) {
            case MENSAJE:
                procesar_mensaje_core(ctx, socket_cliente, core_id);
                break;
            default:
                log_warning(ctx->logger, "Operacion desconocida del CORE %d", core_id);
                break;
        }
    }
    return NULL;
}

void iniciar_servidor_planificador(t_contexto_comunicacion* ctx) {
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


void iniciar_proceso_0(t_contexto_comunicacion* ctx, char* path_codigo){
  iniciar_planificacion(ctx, path_codigo);
  
}
void iniciar_comunicacion_con_placa(t_contexto_comunicacion* ctx, char*path_codigo){
  t_buffer* buffer = buffer_create();
  buffer_add_string(buffer,path_codigo);
  enviar_paquete(ctx->socket_placa,PATH_CODIGO,buffer);
}

void iniciar_comunicacion_con_core(t_contexto_comunicacion* ctx){
  t_pcb_core proceso_inicial;
  inicializar_contexto_ejecucion(&proceso_inicial.ctx_ejecucion);
  proceso_inicial.id_proceso = 0;
  comunicar_a_Core_proceso_inicial(proceso_inicial,ctx);
  // log_info(ctx->logger,"##(%d) Se crea el Job - Estado : %s",proceso_inicial.id_proceso,)
}



void procesar_llegada(t_pcb* proceso, t_contexto_comunicacion* ctx_comunicacion){
  switch (proceso->info_plani->estado_proceso_actual)
  {
    case ESTADO_NEW:
    planificador_largo_plazo(proceso,ctx_comunicacion);
    break;

    case ESTADO_EXIT:
    planificador_largo_plazo(proceso,ctx_comunicacion);
    break;

    case ESTADO_READY:
    planificador_corto_plazo(proceso,ctx_comunicacion);
    break;
    
  default:
    log_info(ctx_comunicacion->logger,"ESTADO DEL PROCESO DESCONOCIDO");
    break;
  }
}
void planificador_largo_plazo(t_pcb* pcb, t_contexto_comunicacion* ctx_comunicacion){
  int estado_auxiliar;
  if(queue_is_empty(cola_ready)&&queue_is_empty(cola_block)){
    pcb->info_plani->estado_proceso_anterior = pcb->info_plani->estado_proceso_actual;
    pcb->info_plani->estado_proceso_actual = ESTADO_READY;
  }else if(pcb->info_plani->estado_proceso_actual == ESTADO_EXEC){
    t_buffer* buffer = NULL;
    buffer_add_int(buffer,pcb->info_plani->id_proceso); 
    enviar_paquete(ctx_comunicacion->socket_placa,FINALIZAR_JOB,buffer);
    pcb->info_plani->estado_proceso_anterior = pcb->info_plani->estado_proceso_actual;
    pcb->info_plani->estado_proceso_actual = ESTADO_EXIT;
  }
}

void planificador_corto_plazo(t_pcb* proceso,t_contexto_comunicacion ctx_comunicacion){
  char* tipo_algoritmo = config_get_string_value(ctx_comunicacion.config,"ALGORITMO_PLANIFICACION");
  int code_algoritmo = obtener_codigo_de_algoritmo(tipo_algoritmo);
  switch (code_algoritmo)
  {
    case FIFO:
      planificar_segun_fifo(proceso);
    break;
    
    case RR:
    /* code */
    break;

    case HRRN:
    /* code */
    break;
    
    case ALGORITMO_PLANIFICACION_DESCONOCIDO:
      log_info(ctx_comunicacion.logger,"Algoritmo de planificacion desconocido");
    break;

    default:
      log_info(ctx_comunicacion.logger,"Problemas en la deteccion del algoritmo de planificacion");    
    break;
  }
}

void planificar_segun_fifo(t_pcb* proceso){
  
  pthread_mutex_lock(&ctx->m_ready);
  t_pcb* pcb = list_remove(ctx->cola_ready, 0); // Tanto FIFO como RR toman el primero
  pthread_mutex_unlock(&ctx->m_ready);
}
int obtener_codigo_de_algoritmo(char* tipo_algoritmo){
  if(strcasecmp(tipo_algoritmo,"FIFO")==0) return FIFO;
  else if(strcasecmp(tipo_algoritmo,"RR")==0) return RR;
  else if(strcasecmp(tipo_algoritmo,"HRRN")==0) return HRRN;
  else return ALGORITMO_PLANIFICACION_DESCONOCIDO;
}

void iniciar_planificacion(t_contexto_comunicacion* ctx, char*path_codigo){
  iniciar_comunicacion_con_placa(ctx,path_codigo);
  iniciar_comunicacion_con_core(ctx);
}

void comunicar_a_Core_proceso_inicial(t_pcb_core proceso,t_contexto_comunicacion* ctx_comunicacion){
  t_buffer* buffer = buffer_create();
  buffer_add(buffer,&proceso,sizeof(t_pcb_core));
  enviar_paquete(	list_get(ctx_comunicacion->socket_cores,0),ATENDER_PROCESO,buffer);
}

// int core_disponible(t_contexto_comunicacion* ctx_comunicacion){
//   for(int i=0;i<10;i++){
//     enviar_codigo(ctx_comunicacion->socket_cores[i],CONSULTA_CPU_LIBRE);
//     if(recibir_operacion())
//   }
// }