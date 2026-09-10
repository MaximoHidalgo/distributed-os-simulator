#include <utils/hello.h>

void saludar(char* quien) {
    printf("Hola desde %s!!\n", quien);
}

void preparacionConfig(t_config** config_planificador,char* ubicacion_config){
  *config_planificador = config_create (ubicacion_config);
}
void preparacionLogger(t_config* config_planificador, t_log** logger, char*name_proceso_log){
  char* level_log = config_get_string_value (config_planificador, "LOG_LEVEL");
  int log_level = atoi(level_log);
  *logger = log_create("log.log", name_proceso_log, 1, log_level);
}
void preparacionBasica_config_logger(t_config** config_planificador,char* path_config,t_log**logger,char*name_proceso_log){
  preparacionConfig(config_planificador,path_config);
  preparacionLogger(*config_planificador, logger,name_proceso_log);
}

//                          HANDSHAKES
int realizar_handshake(t_paquete_cominicacion* paquete, int tamanio_paquete, int socket_conexion){
  paquete->codigo_operacion = HANDSHAKE;
  paquete->tamanio_paquete = sizeof(tamanio_paquete);
  paquete->paquete= paquete;
  
  int respuesta_handshake;
  
  send(socket_conexion,(void*)paquete,sizeof(tamanio_paquete),0);
  recv(socket_conexion,&respuesta_handshake,sizeof(int),MSG_WAITALL);
  if(respuesta_handshake==HANDSHAKE_EXITOSO) return HANDSHAKE_EXITOSO;
  else return HANDSHAKE_FALLIDO;
}

void atender_respuesta_handshake(int respuesta_handshake,t_log* log_core,char* nameModulo){
  if(respuesta_handshake==HANDSHAKE_EXITOSO) {
      log_info(log_core,"## Conectado a %s exitosamente.",nameModulo);
  } else if(respuesta_handshake==HANDSHAKE_FALLIDO){
      log_error(log_core,"## Fallo de Handshake con %s.",nameModulo);
  } else {
    log_error(log_core,"## Fallo de Handshake, devolucion desconocida.");
    exit(1);
  }
}
