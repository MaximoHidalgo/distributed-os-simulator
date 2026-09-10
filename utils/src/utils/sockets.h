#ifndef SOCKETS_H
#define SOCKETS_H

#define _GNU_SOURCE

//                            bibliotecas basicas a usar
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdbool.h>

//                            bibliotecas a usar para conexion

#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
#include "enum_general.h"
typedef struct {
  uint32_t size; // Tamaño del payload
  void* stream; // Payload
} t_buffer;

typedef struct {
  uint8_t codigo_operacion;
  t_buffer* buffer;
} t_paquete;

typedef struct {
  int codigo_operacion;
  int tamanio_paquete;
  void* paquete;
} t_paquete_cominicacion;

int recibir_paquete(int socket_conexion, int* tamanio_buffer, void* stream);

//=======================================================================================================
//                      FUNCIONES NECESARIA PARA LA CONEXION

/// @brief Obtiene la información necesaria para crear un socket
/// @param ip_servidor es la IP que utilizará el socket
/// @param puertoServidor es el puerto que utilizará el socket
/// @param tipoSocketACrear indica si el socket será cliente o servidor
/// @return retorna la información necesaria para crear el socket
struct addrinfo* traerServerInfoParaCrearSocket(char*, char*, int);

/// @brief Crea un socket utilizando la información obtenida
/// @param server_info contiene la información necesaria para crear el socket
/// @return retorna el descriptor del socket(o sea, el socket conexion) creado
int crearSocket(struct addrinfo *server_info);

/// @brief Cierra un socket y libera sus recursos
/// @param socket es el descriptor del socket(o sea, el socket conexion) que se desea cerrar
void liberarSocket(int socket);

//=======================================================================================================
//                      FUNCIONES DE CONEXION DEL CLIENTE

/// @brief Funcion para conectar el cliente con un servidor
/// @param puertoServidor es el puerto al que se debe conectar el cliente
/// @param ip_servidor es la IP al que se debe conectar el cliente
/// @return retorna el socket de la conexion con el servidor
int conectar(char* puertoServidor, char* ip_servidor);


//=======================================================================================================
//                      FUNCIONES DE CONEXION DEL SERVIDOR

/// @brief funcion que abre conexion en modo servidor, asigna un puerto, lo fijo como solo de modo escucha
/// @param puerto es el puerto al que se debe conectar el cliente
/// @return retorna el socket escuchar del servidor
int abrir_conexion(char* puerto);


/// @brief funcion que acepta las conexiones con el cliente
/// @param socket_servidor es el socket escucha del servidor que se usara para las conexiones
/// @return retorna el socket conexion, que es el que corresponde al vinculo cliente-servidor
int aceptar_pedidos(int socket_servidor);
#endif