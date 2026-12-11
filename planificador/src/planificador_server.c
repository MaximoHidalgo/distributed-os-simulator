#include "planificador_server.h"
#include "planificador_syscalls.h"
#include "planificador_proceso_inicial.h"
#include "planificador_core.h"


#include <signal.h>

static volatile sig_atomic_t planificador_aceptando = 1;

void solicitar_cierre_planificador(void) {
    planificador_aceptando = 0;
}

void iniciar_servidor_planificador(t_contexto_planificador* ctx) {
    if (pthread_create(&ctx->th_loader, NULL, hilo_servicio_loader, ctx) == 0 &&
        pthread_create(&ctx->th_labeler, NULL, hilo_servicio_labeler, ctx) == 0 &&
        pthread_create(&ctx->th_logger, NULL, hilo_servicio_logger, ctx) == 0) {
        ctx->hilos_servicios_activos = true;
    }

    char* puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");
    ctx->socket_servidor = abrir_conexion(puerto_escucha);
    if (ctx->socket_servidor == -1) {
        log_error(ctx->logger, "Fallo al iniciar servidor de Planificador");
        exit(EXIT_FAILURE);
    }

    log_info(ctx->logger, "Servidor escuchando en %s", puerto_escucha);
    planificador_aceptando = 1;
    while (planificador_aceptando && ctx->ejecutando) {
        int socket_cliente = aceptar_pedidos(ctx->socket_servidor);
        if (socket_cliente == -1) {
            if (!planificador_aceptando || !ctx->ejecutando) break;
            continue;
        }
        t_hilo_cliente* hilo_info = malloc(sizeof(t_hilo_cliente));
        hilo_info->ctx = ctx;
        hilo_info->socket_cliente = socket_cliente;
        pthread_t hilo;
        pthread_create(&hilo, NULL, atender_core, hilo_info);
        pthread_detach(hilo);
    }
}

int conectarAPlaca(t_config*config){
    char* ip_placa = config_get_string_value(config, "IP_PLACA");
    char* puerto_placa = config_get_string_value(config, "PUERTO_PLACA");
    return conectar(ip_placa, puerto_placa);
}
int conectarStorage(t_config*config){
    char* ip_storage = config_get_string_value(config, "IP_STORAGE");
    char* puerto_storage = config_get_string_value(config, "PUERTO_STORAGE");
    return conectar(ip_storage, puerto_storage);
}
void operacionHandShakeComoCliente(int socketConexion, int moduloIndentificarse, int idSiEsNecesario, char* moduloServidor, t_log*logger){
    int respuestaDelHandShake = realizar_handshake(socketConexion, moduloIndentificarse, idSiEsNecesario);
    atender_respuesta_handshake(respuestaDelHandShake, logger, moduloServidor);
}

void conectarseAServidores(t_contexto_planificador*ctx,t_config*config,t_log*logger){
    int socketConexionConPlaca = conectarAPlaca(config);
    if (socketConexionConPlaca == -1) {
        log_error(logger, "No se pudo conectar a PLACA");
        exit(EXIT_FAILURE);
    }
    ctx->socket_placa = socketConexionConPlaca;
    operacionHandShakeComoCliente(socketConexionConPlaca,PLANIFICADOR,0,"PLACA",logger);

    int socketConexionConStorage = conectarStorage(config);
    if (socketConexionConStorage == -1) {
        log_error(logger, "No se pudo conectar a STORAGE");
        exit(EXIT_FAILURE);
    }
    ctx->socket_storage = socketConexionConStorage;
    operacionHandShakeComoCliente(socketConexionConStorage,PLANIFICADOR,0,"STORAGE",logger);
}



void iniciar_comunicacion_con_core(t_contexto_planificador* ctx){
  t_pcb_core proceso_inicial;
  inicializar_contexto_ejecucion(&proceso_inicial.ctx_ejecucion);
  proceso_inicial.id_proceso = 0;
  comunicar_a_Core_proceso_inicial(proceso_inicial,ctx);
  // log_info(ctx->logger,"##(%d) Se crea el Job - Estado : %s",proceso_inicial.id_proceso,)
}

void* hilo_escuchar_placa(void* arg) {
    (void)arg;
    return NULL;
}


void comunicar_a_Core_proceso_inicial(t_pcb_core proceso,t_contexto_planificador* ctx_comunicacion){
  t_buffer* buffer = buffer_create();
  buffer_add(buffer,&proceso,sizeof(t_pcb_core));
  if (!enviar_paquete_a_core(ctx_comunicacion, 0, ATENDER_PROCESO, buffer)) {
    log_error(ctx_comunicacion->logger, "No hay una conexión activa con CORE 0");
  }
  buffer_destroy(buffer);
}
