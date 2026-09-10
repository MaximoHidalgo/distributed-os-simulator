#ifndef ESTRUCTURAS_DE_COMUNICACION_H
#define ESTRUCTURAS_DE_COMUNICACION_H

//=======================================================================================================
//                      ESTRUCTURAS UTILES PARA COMUNICACION MULTIHILO
typedef struct {
  int socket_conexion;
  int tipo_operacion;
} t_parametros_conexion;

typedef struct {
  t_contexto_planificacion* contexto_planificacion;
  int socket_conexion;
  char* mensaje_operacion;
} t_parametros_atencion_cliente;

typedef struct {
  t_configYRegistros config_y_registros;
} t_parametros_de_planificacion;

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



//=======================================================================================================
//                      TIPOS DE OPERACIONES CON CLIENTES 
typedef enum {HANDSHAKE,RECIBIR_MENSAJE} t_operaciones_servidor;

#endif