#include "main.h"
typedef struct {
  int socket_conexion_placa; 
  int socket_conexion_storage;
  int* socket_conexion_a_cores;
} t_socket_conexion;

typedef struct {
  t_socket_conexion sockets_de_conexiones;
  int socket_servidor;
}  t_sockets_planificador;

typedef struct {
  char*puerto_planificador;
  char*ip_placa;
  char*puerto_placa;
  char*ip_storage;
  char*puerto_storage;
} t_ips_y_puertos;

typedef struct {
  t_config* config_planificador;
  t_log* logger;
} t_configYRegistros;

typedef struct {
  t_ips_y_puertos ips_Y_Puertos;
  t_sockets_planificador sockets_planificador;
  t_configYRegistros config_y_logger;
} t_contexto_planificacion;

typedef struct {
  uint32_t size; // Tamaño del payload
  void* stream; // Payload
} t_buffer;

typedef struct {
  uint8_t codigo_operacion;
  t_buffer* buffer;
} t_paquete;

int recibir_paquete(int socket_conexion, int* tamanio_buffer, void* stream);
void preparacionConfig(t_config* config);
void preparacionLogger(t_config* config, t_log* logger);
void preparacionBasicaPlanificador(t_config*,t_log*);

void extraer_puertos_necesarios(t_config* config_planificador,char*puerto_planificador,char*puerto_placa,char*puerto_storage);
void extraer_ips_necesarios(  t_config* config_planificador,char*ip_placa, char*ip_storage);
void extraer_info_Conexion(t_config*,t_ips_y_puertos*);



void conectarAServidores(t_ips_y_puertos,t_socket_conexion*);
void iniciar_servidor(t_ips_y_puertos ,t_sockets_planificador*);

void iniciar_conexiones_planificador(t_ips_y_puertos,t_sockets_planificador*);
void iniciar_planificador_largo_plazo(t_log* logger);
void  iniciar_planificador_mediano_plazo(t_log* logger);
void  iniciar_planificador_corto_plazo(t_log* logger);
void iniciar_planificadores(t_log*);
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
  *contexto_planificacion->sockets_planificador.sockets_de_conexiones.socket_conexion_a_cores = malloc(sizeof(int));
  contexto_planificacion->sockets_planificador.sockets_de_conexiones.socket_conexion_a_cores[idCore] = socket_conexion_a_core;
}

void* iniciar_planificacion(void* contextoPlanificacion){
  t_contexto_planificacion* contexto_planificacion = (t_contexto_planificacion*)contextoPlanificacion;
  pthread_t hilo1_conexionConPlaca;
  pthread_t hilo2_conexionConStorage;
  pthread_t hilo3_conexionConCore;

  pthread_create(&hilo1_conexionConPlaca, NULL, conexion_a_placa, (void*)contexto_planificacion);
  pthread_detach(hilo1_conexionConPlaca);
  pthread_create(&hilo2_conexionConStorage, NULL, conexion_a_storage, (void*)contexto_planificacion);
  pthread_detach(hilo2_conexionConStorage);

  iniciar_planificadores(contexto_planificacion->config_y_logger.logger);
  
  while(1){
    iniciar_servidor(contexto_planificacion->ips_Y_Puertos,&(contexto_planificacion->sockets_planificador));
    pthread_create(&hilo3_conexionConCore, NULL, atender_cliente_core, (void*)contexto_planificacion);
    pthread_detach(hilo3_conexionConCore);
  }
}


int main(int argc, char* argv[]) {          
  pthread_t hilo0_desencadenante;
  t_contexto_planificacion* argPlani = malloc(sizeof(t_contexto_planificacion)); //argumentos de planificador
  preparacionBasicaPlanificador(argPlani->config_y_logger.config_planificador,argPlani->config_y_logger.logger);
  extraer_info_Conexion(argPlani->config_y_logger.config_planificador, &(argPlani->ips_Y_Puertos));
  pthread_create(&hilo0_desencadenante, NULL, iniciar_planificacion, NULL);
  saludar("planificador");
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

void iniciar_planificadores(t_log* logger){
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

}

void* conexion_a_storage(void* contextoPlanificacion){
  t_contexto_planificacion contexto_Planificacion = *(t_contexto_planificacion*)(contextoPlanificacion);
  int* socket_conexion_a_storage = &contexto_Planificacion.sockets_planificador.sockets_de_conexiones.socket_conexion_storage;
  char* puerto_a_storage = contexto_Planificacion.ips_Y_Puertos.puerto_storage;
  char* ip_a_storage = contexto_Planificacion.ips_Y_Puertos.ip_storage; 
  *socket_conexion_a_storage= conectar(puerto_a_storage,ip_a_storage);

}

int recibir_paquete(int socket_conexion, int* tamanio_buffer, void* stream){
  
  int codigo_operacion;
  recv(socket_conexion, &codigo_operacion, sizeof(int), 0);
  recv(socket_conexion, tamanio_buffer, sizeof(int), 0);
  stream = malloc(*tamanio_buffer);
  recv(socket_conexion,stream,*tamanio_buffer,MSG_WAITALL); //MSG_WAITALL: Esperá hasta recibir todos los bytes que te pedí, si es posible
  return codigo_operacion;
}