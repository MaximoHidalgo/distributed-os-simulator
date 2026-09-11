#include "includes/main.h"


void extraer_puertos_necesarios(t_config* config_planificador,char*puerto_planificador,char*puerto_placa,char*puerto_storage);
void extraer_ips_necesarios(  t_config* config_planificador,char*ip_placa, char*ip_storage);
void extraer_info_Conexion(t_config*,t_ips_y_puertos*);



void conectarAServidores(t_ips_y_puertos,t_socket_conexion*);
void iniciar_servidor(t_ips_y_puertos ,t_sockets_planificador*);

void iniciar_conexiones_planificador(t_ips_y_puertos,t_sockets_planificador*);
void iniciar_planificador_largo_plazo(t_log* logger);
void  iniciar_planificador_mediano_plazo(t_log* logger);
void  iniciar_planificador_corto_plazo(t_log* logger);
void* iniciar_planificadores(void*);
void* conexion_a_placa(void*);
void* conexion_a_storage(void*);
void* atender_cliente_core(void*);
bool operacion_handshake(int,int* idCore);


bool operacion_handshake(int socket_conexion,int* idCore){
  int tamanio_buffer;
  t_buffer* buffer;
  int codigo_operacion;
  codigo_operacion = recibir_paquete(socket_conexion,&tamanio_buffer,buffer);
  if(codigo_operacion != HANDSHAKE)return false;
  *idCore = *(int*)buffer;
  return true;
   
}

void* atender_cliente_core(void*contextoPlanificacion){
  t_contexto_planificacion* contexto_planificacion = (t_contexto_planificacion*)contextoPlanificacion;
  int socket_conexion_a_core = aceptar_pedidos(contexto_planificacion->sockets_planificador.socket_servidor);
  int idCore;
  if(!operacion_handshake(socket_conexion_a_core,&idCore))
  {
    log_error(contexto_planificacion->config_y_logger.logger,"Intento de conexion del cliente fallido. Razones: fallo el handshake.");
    close(socket_conexion_a_core);
    return NULL;    
  }
  log_info(contexto_planificacion->config_y_logger.logger,"Conexion con el cliente exitoso. Razon: handshake compatible.");
  *contexto_planificacion->sockets_planificador.sockets_de_conexiones.socket_conexion_a_cores = (int)malloc(sizeof(int));
  contexto_planificacion->sockets_planificador.sockets_de_conexiones.socket_conexion_a_cores[idCore] = socket_conexion_a_core;
}

void llenarParametrosDelPlanificador(t_parametros_de_planificacion* parametrosPlanificador,t_contexto_planificacion* contextoPlanificador){
  parametrosPlanificador->config_y_registros = contextoPlanificador->config_y_logger;
}

void* iniciar_planificacion(void* contextoPlanificacion){
  t_contexto_planificacion* contexto_planificacion = (t_contexto_planificacion*)contextoPlanificacion;
  t_parametros_de_planificacion parametro_planificador;
  pthread_t hilo1_conexionConPlaca;
  pthread_t hilo2_conexionConStorage;
  pthread_t hilo3_conexionConCore;
  pthread_t hilo4_hilo0_para_planificadores;

  //                                      conexiones necesarias
  pthread_create(&hilo1_conexionConPlaca, NULL, conexion_a_placa, (void*)contexto_planificacion);
  pthread_detach(hilo1_conexionConPlaca);
  pthread_create(&hilo2_conexionConStorage, NULL, conexion_a_storage, (void*)contexto_planificacion);
  pthread_detach(hilo2_conexionConStorage);
  //                                      iniciar planificador largo, mediano y corto plazo
  llenarParametrosDelPlanificador(&parametro_planificador,contexto_planificacion);
  pthread_create(&hilo4_hilo0_para_planificadores, NULL, iniciar_planificadores, (void*)&parametro_planificador);
  pthread_detach(hilo4_hilo0_para_planificadores);

  //                                      atencion de clientes
  iniciar_servidor(contexto_planificacion->ips_Y_Puertos,&(contexto_planificacion->sockets_planificador));
  while(1){
    int socket_conexion = aceptar_pedidos(contexto_planificacion->sockets_planificador.socket_servidor); //este socket se debe guardar donde corresponde segun el tipo de modulo que trate, mediante el handshake
    //pthread_create(&hilo3_conexionConCore, NULL, atender_cliente_core, (void*)contexto_planificacion);
    //atender_cliente
    t_parametros_atencion_cliente* parametros_para_atender_cliente;
    parametros_para_atender_cliente->contexto_planificacion = contexto_planificacion;
    pthread_create(&hilo3_conexionConCore, NULL, atender_cliente, (void*)parametros_para_atender_cliente);
    pthread_detach(hilo3_conexionConCore);
  }
}


int main(int argc, char* argv[]) {          
  pthread_t hilo0_desencadenante;
  t_contexto_planificacion* argPlani = malloc(sizeof(t_contexto_planificacion)); //argumentos de planificador

  argPlani->config_y_logger.config_planificador = NULL;

  argPlani->config_y_logger.logger = NULL;

  //preparacionBasicaPlanificador(argPlani->config_y_logger.config_planificador,argPlani->config_y_logger.logger);
 

  preparacionBasica_config_logger(argPlani->config_y_logger->config,argv[1],argPlani->config_y_logger->logger,"PLANIFICADOR");

  extraer_info_Conexion(argPlani->config_y_logger.config_planificador, &(argPlani->ips_Y_Puertos));
  pthread_create(&hilo0_desencadenante, NULL, iniciar_planificacion, NULL);
  
  pthread_join(hilo0_desencadenante, NULL);
  return 0;
}

//                            funciones de preparacion
void preparacionConfig(t_config* config_planificador){
  config_planificador = 	config_create ("./configs/configuracion_de_planificador.config");
}
void preparacionLogger(t_config* config_planificador, t_log* logger){
  char* level_log = config_get_string_value (config_planificador, "LOG_LEVEL");
  logger = log_create("log.log", "Servidor", 1, LOG_LEVEL_DEBUG);
}
void preparacionBasicaPlanificador(t_config* config_planificador,t_log*logger){
  preparacionConfig(config_planificador);
  preparacionLogger(config_planificador, logger);
}
//                            funciones para conexion entre modulos
void extraer_puertos_necesarios(t_config* config_planificador,char*puerto_planificador,char*puerto_placa,char*puerto_storage){
  puerto_planificador = config_get_string_value (config_planificador, "PUERTO_ESCUCHA"); //Extraccion del PUERTO a utilizar como servidor
  puerto_placa = config_get_string_value (config_planificador, "PUERTO_PLACA"); //Extraccion PUERTO de la PLACA
  puerto_storage = config_get_string_value (config_planificador, "PUERTO_STORAGE"); //Extraccion del PUERTO de la STORAGE
}

void extraer_ips_necesarios(  t_config* config_planificador,char*ip_placa, char*ip_storage){
  ip_placa = config_get_string_value (config_planificador, "IP_PLACA"); //Extraccion del IP de la PLACA
  ip_storage = config_get_string_value (config_planificador, "IP_STORAGE"); //Extraccion del IP del STORAGE
}

void extraer_info_Conexion(t_config* config_planificador, t_ips_y_puertos* ipsYPuertos){
  extraer_puertos_necesarios(config_planificador,ipsYPuertos->puerto_planificador,ipsYPuertos->puerto_placa,ipsYPuertos->puerto_storage);
  extraer_ips_necesarios(config_planificador,ipsYPuertos->ip_placa,ipsYPuertos->puerto_storage);
}

void conectarAServidores(t_ips_y_puertos ipsYPuertos,t_socket_conexion* socket_conexion){
  socket_conexion->socket_conexion_placa = conectar(ipsYPuertos.puerto_placa,ipsYPuertos.ip_placa); //1 parte: conexion con placa
  socket_conexion->socket_conexion_storage = conectar(ipsYPuertos.puerto_storage,ipsYPuertos.ip_storage);  //1 parte: conexion con storage
}

void iniciar_servidor(t_ips_y_puertos ipsYPuertos,t_sockets_planificador* sockets_planificador){
  sockets_planificador->socket_servidor = abrir_conexion(ipsYPuertos.puerto_planificador);
}

void iniciar_conexiones_planificador(t_ips_y_puertos ipsYPuertos, t_sockets_planificador* sockets_planificador){
  conectarAServidores(ipsYPuertos,&(sockets_planificador->sockets_de_conexiones));
  iniciar_servidor(ipsYPuertos ,sockets_planificador);
}

//                  planificadores
void iniciar_planificador_largo_plazo(t_log* logger){
  log_info(logger,"PLANIFICADOR LARGO PLAZO INICIALIZADO");
}
void  iniciar_planificador_mediano_plazo(t_log* logger){
  log_info(logger,"PLANIFICADOR MEDIANO PLAZO INICIALIZADO");
}
void  iniciar_planificador_corto_plazo(t_log* logger){
  log_info(logger,"PLANIFICADOR CORTO PLAZO INICIALIZADO");
}

void* iniciar_planificadores(void* parametros){
  //t_parametros_de_planificacion
  t_parametros_de_planificacion* parametros_planificaccion = (t_parametros_de_planificacion*)parametros;
  t_log* logger = parametros_planificaccion->config_y_registros.logger;
  iniciar_planificador_largo_plazo(logger);
  iniciar_planificador_mediano_plazo(logger);
  iniciar_planificador_corto_plazo(logger);
}

void* conexion_a_placa(void* contextoPlanificacion){
  t_contexto_planificacion contexto_Planificacion = *(t_contexto_planificacion*)(contextoPlanificacion);
  int* socket_conexion_a_placa = &contexto_Planificacion.sockets_planificador.sockets_de_conexiones.socket_conexion_placa;
  char* puerto_a_placa = contexto_Planificacion.ips_Y_Puertos.puerto_placa;
  char* ip_a_placa = contexto_Planificacion.ips_Y_Puertos.ip_placa; 
  *socket_conexion_a_placa= conectar(puerto_a_placa,ip_a_placa);

};

void* conexion_a_storage(void* contextoPlanificacion){
  t_contexto_planificacion contexto_Planificacion = *(t_contexto_planificacion*)(contextoPlanificacion);
  int* socket_conexion_a_storage = &contexto_Planificacion.sockets_planificador.sockets_de_conexiones.socket_conexion_storage;
  char* puerto_a_storage = contexto_Planificacion.ips_Y_Puertos.puerto_storage;
  char* ip_a_storage = contexto_Planificacion.ips_Y_Puertos.ip_storage; 
  *socket_conexion_a_storage= conectar(puerto_a_storage,ip_a_storage);

};




void* atender_cliente(void* parametros){
  t_parametros_atencion_cliente client_ctx = *(t_parametros_atencion_cliente*)parametros;
  int tamanio_paquete;
  int modulo;
  int codigo_operacion;

  codigo_operacion = recibir_paquete(client_ctx.socket_conexion,&tamanio_paquete,&modulo);
  switch (codigo_operacion)
  {
  case HANDSHAKE:
    recv(client_ctx.socket_conexion,&modulo,sizeof(int),NULL);
    actualizar_contexto_conexion(client_ctx.contexto_planificacion,modulo, client_ctx.socket_conexion);
    
    break;
  
  default:
    break;
  };

}
void logear_handshake(int modulo, int socket_conexion, t_log* logger){
  switch (modulo)
  {
  case CORE:
    int idCore;
    recv(socket_conexion,&idCore,sizeof(int),NULL);
    log_info(logger, "Conexión recibida: %s Módulo: <NOMBRE_MODULO_CONECTADO> ");
    log_info(logger, "CONEXION CON EL MODULO CORE: EXITOSO.");
     
    break;
  
  default:
    break;
  }
  
}

