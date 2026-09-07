#ifndef ESTRUCTURAS_DE_COMUNICACION_H
#define ESTRUCTURAS_DE_COMUNICACION_H

//=======================================================================================================
//                      ESTRUCTURAS UTILES PARA COMUNICACION MULTIHILO
typedef struct {
  int socket_conexion;
  int tipo_operacion;
} t_parametros_conexion;

//=======================================================================================================
//                      TIPOS DE OPERACIONES CON CLIENTES 
typedef enum {HANDSHAKE,RECIBIR_MENSAJE} t_operaciones_servidor;

#endif