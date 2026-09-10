#include <utils/hello.h>
//conectarse al planificador y placa
//inicializar con un id
#include <stdlib.h>
#include "utils/sockets.h"
#include <commons/log.h>
#include <commons/config.h>
#include <string.h>
#include "utils/enum_general.h"

typedef struct{
  int modulo;
  int id;
} t_handshake_core;

void preparar_core(t_config*config_core,char**ip_planificador,char**puerto_planificador,char**ip_placa,char**puerto_placa);
void empaquetar_handshake_core(t_handshake_core* core_handshake, int id_core);
char* moduloCorrespondienteA(int socket_conexion,int socket_plani, int socket_placa);

int main(int argc, char* argv[]) {
  
  int id = atoi(argv[2]);
  t_config* config_core = NULL;
  t_log* log_core = NULL;

  
  char name_log[100];
  snprintf(name_log, sizeof(name_log), "CORE_%s", argv[2]);
  
  preparacionBasica_config_logger(&config_core,argv[1],&log_core,name_log);

  char* ip_planificador;
  char* puerto_planificador;
  char* ip_placa;
  char* puerto_placa;

  preparar_core(config_core,&ip_planificador,&puerto_planificador,&ip_placa,&puerto_placa);
  t_handshake_core datos_handshake;
  t_paquete_cominicacion paquete_handshake; //es el paquete en si, contiene los datos da core para el handshake y la operacion a comunicar
  empaquetar_handshake_core(&datos_handshake,id); //guarda datos de core para handsheak

  int socket_conexion_plani = conectar(puerto_planificador,ip_planificador);
  if(!esConexionExitosa(socket_conexion_plani,log_core,"PLANIFICADOR")) abort();

  int handshake_con_plani = realizar_handshake(&paquete_handshake, sizeof(paquete_handshake),socket_conexion_plani);
  atender_respuesta_handshake(handshake_con_plani,log_core,"Planificador");
  
  int socket_conexion_placa = conectar(puerto_placa,ip_placa);
  if(!esConexionExitosa(socket_conexion_plani,log_core,"PLACA")) abort();

  int handshake_con_placa = realizar_handshake(&paquete_handshake, sizeof(paquete_handshake),socket_conexion_placa);
  atender_respuesta_handshake(handshake_con_placa,log_core,"Placa");
  if(!esConexionExitosa(socket_conexion_placa,log_core,"PLACA")) exit(1);
  log_info(log_core,"Handshake necesario realizados.");
  log_info(log_core,"Comenzando a operar: ...");

  int idProceso = 0;//hardcodeado
  int codigo_operacion;
  int socket_conexion = 0;
  int tamanio_paquete;
  while(1){

    log_info(log_core,"Esperando un nuevo JID del planificador");
    if(recv(socket_conexion_plani,&codigo_operacion,sizeof(int),MSG_WAITALL)) socket_conexion = socket_conexion_plani;
    else if(recv(socket_conexion_placa,&codigo_operacion,sizeof(int),MSG_WAITALL)) socket_conexion = socket_conexion_placa;
    
    log_info(log_core,"ID proceso %d",idProceso);

    switch (codigo_operacion)
    {
      case MENSAJE:
        char* mensaje = NULL;
        char* modulo;

        int tamanioCodigoOperacion = sizeof(int);
        recibir_paquete(socket_conexion,&tamanioCodigoOperacion,&tamanio_paquete); //socket, tamanio del tamanio del buffer, variable tamanio
        recibir_paquete(socket_conexion,&tamanio_paquete,mensaje);
        modulo = moduloCorrespondienteA(socket_conexion, socket_conexion_plani, socket_conexion_placa);

        log_info(log_core,"MENSAJE DE %s:%s",modulo,mensaje);
      break;
      
      default:
        log_warning(log_core, "Operación desconocida: %d", idProceso);
        idProceso = 0;
        return -1;
      break;
    }
  }
  
  
  return 0;
}

void preparar_core(t_config*config_core,char**ip_planificador,char**puerto_planificador,char**ip_placa,char**puerto_placa){
  *ip_planificador = config_get_string_value (config_core, "IP_PLANIFICADOR");
  *puerto_planificador = config_get_string_value (config_core, "PUERTO_PLANIFICADOR");

  *ip_placa = config_get_string_value (config_core, "IP_PLACA");
  *puerto_placa = config_get_string_value (config_core, "PUERTO_PLACA");
}

void empaquetar_handshake_core(t_handshake_core* core_handshake, int id_core){
  core_handshake->modulo = CORE;
  core_handshake->id = id_core;
}

char* moduloCorrespondienteA(int socket_conexion,int socket_plani, int socket_placa){
  if(socket_conexion==socket_plani) return "PLANIFICADOR";
  else if(socket_conexion==socket_placa) return "PLACA";
  return NULL;
}

