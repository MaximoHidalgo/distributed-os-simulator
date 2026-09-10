#include <utils/hello.h>
#include <utils/sockets.h>
#include <utils/enum_general.h>
// typedef struct {
//     int cliente_fd;
//     t_estructura_comunicacion* ctx;
// } t_args_hilo_cliente;

typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    
    char* base_path;
    int socket_conexion_core;
    int socket_conexion_planificador;
    
    //t_list* programas;
} t_estructura_comunicacion1;

typedef struct {
    int socket_conexion;
    t_log* log_placa;
} t_estructura_comunicacion;

typedef struct {
  int operacion;
  int modulo;
  int id;
}t_handshake;


void* atender_cliente(void*);

int main(int argc, char* argv[]) {
  
  // ../config
  t_config* config_placa = config_create(argv[1]);
  char* level_log = config_get_string_value (config_placa, "LOG_LEVEL");
  int log_level = atoi(level_log);
  t_log* log_placa = log_create("../placa.log", "PLACA", true, log_level);
  
  char* puerto_placa = config_get_string_value (config_placa, "PUERTO_ESCUCHA");

  int socket_servidor = abrir_conexion(puerto_placa);
  
  if(socket_servidor == -1) {
    return -1;
  }

  log_info(log_placa, "Placa lista para recibir clientes en el puerto %s", puerto_placa);


  while(1){
    int socket_conexion = aceptar_pedidos(socket_servidor);
    if(socket_conexion == -1) continue;

    t_estructura_comunicacion* arg_client = malloc(sizeof(t_estructura_comunicacion));
    arg_client->log_placa = log_placa;
    pthread_t hilo_cliente;
        pthread_create(&hilo_cliente, NULL, (void*)atender_cliente, arg_client);
        pthread_detach(hilo_cliente); 
  }

  return 0;
}

void* atender_cliente(void* parametros){
  t_estructura_comunicacion arg_client = *(t_estructura_comunicacion*)parametros;
  //arg_client.
  int operacion;
  //int tamanio_buffer;
  int modulo;
  operacion = recv(arg_client.socket_conexion,&operacion,sizeof(int),MSG_WAITALL); 
  while (1) {

    switch(operacion) {
      case HANDSHAKE:
        int id;
        recv(arg_client.socket_conexion,&modulo,sizeof(int),MSG_WAITALL);
        if(modulo==CORE){
          recv(arg_client.socket_conexion,&id,sizeof(int),MSG_WAITALL);
          log_info(arg_client.log_placa, "## Módulo: CORE | Modulo: %d",id);
        }
        
        if(modulo==PLANIFICADOR){
          log_info(arg_client.log_placa, "## Módulo: PLANIFICADOR");
        }
      default:
          log_warning(arg_client.log_placa, "Operación desconocida: %d", operacion);
          close(arg_client.socket_conexion);
          return NULL;
    }

    
}
}
