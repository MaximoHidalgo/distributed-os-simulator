#include <utils/hello.h>
//conectarse al planificador y placa
//inicializar con un id
#include <stdlib.h>
#include "utils/sockets.h"
#include <commons/log.h>
#include <commons/config.h>
#include <string.h>
#include "utils/enum_general.h"
//log
//config --1
//id --2
//                 
typedef struct {
  int operacion;
  int modulo;
  int id;
}t_handshake;

int main(int argc, char* argv[]) {
  
  //                  extraccion de datos iniciales
  int id = atoi(argv[2]);
  t_config* config_core = config_create (argv[1]);
  char* level_log = config_get_string_value (config_core, "LOG_LEVEL");
  int log_level = atoi(level_log);

  //char* name_log = strcat("CORE_",argv[2]);
  char name_log[100];
  snprintf(name_log, sizeof(name_log), "CORE_%s", argv[2]);
  t_log* log_core = log_create("../core.log", name_log, true, log_level);

  
//  t_log* log_core = log_create ("../core.log", name_log, true, log_level); 
  
  char* ip_planificador = config_get_string_value (config_core, "IP_PLANIFICADOR");
  char* puerto_planificador = config_get_string_value (config_core, "PUERTO_PLANIFICADOR");

  char* ip_placa = config_get_string_value (config_core, "IP_PLACA");
  char* puerto_placa = config_get_string_value (config_core, "PUERTO_PLACA");

  int socket_conexion_plani = conectar(puerto_planificador,ip_planificador);
  int respuesta;

  t_handshake handshake_core={HANDSHAKE,CORE,id};

  if(socket_conexion_plani!=-1){
    send(socket_conexion_plani,&handshake_core,sizeof(handshake_core),0);
    recv(socket_conexion_plani,&respuesta,sizeof(int),MSG_WAITALL);
    if(respuesta==0) {
        log_info(log_core,"## Conectado a Planificador exitosamente.");
    } else {
        log_error(log_core,"## Fallo de Handshake con planificador.");
    }
  }else{
    log_error(log_core,"## Fallo de conexion con Planificador.");
    exit(0);
  }    

  int socket_conexion_placa = conectar(puerto_placa,ip_placa);

  if(socket_conexion_placa!=-1){
    send(socket_conexion_placa,&handshake_core,sizeof(handshake_core),0);
    recv(socket_conexion_placa,&respuesta,sizeof(int),MSG_WAITALL);
    if(respuesta==0) {
        log_info(log_core,"## Conectado a Placa exitosamente.");
    } else {
        log_error(log_core,"## Fallo de Handshake con placa.");
    }
  }else{
      log_error(log_core,"## Fallo de conexion con Placa.");
  }    

  int process_ID = 0;

  while(1){
    log_info(log_core,"Esperando un nuevo JID del planificador");
    recv(socket_conexion_plani,&(process_ID),sizeof(int),MSG_WAITALL);
    log_info(log_core,"ID proceso %d",process_ID);

    switch (process_ID)
    {
      case 1:
        //hacer algo
        break;
      
      default:
        log_warning(log_core, "Operación desconocida: %d", process_ID);
        return -1;
      break;
    }
  }
  
  
  return 0;
}
