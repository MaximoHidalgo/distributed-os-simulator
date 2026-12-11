#ifndef SOCKETS_H
#define SOCKETS_H

#define _GNU_SOURCE

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdbool.h>
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
#include "../dominio/enum_general.h"
#include "../protocolo/protocolo.h"

//=======================================================================================================
//                      FUNCIONES NECESARIA PARA LA CONEXION

struct addrinfo* traerServerInfoParaCrearSocket(char*, char*, int);
int crearSocket(struct addrinfo *server_info);
void liberarSocket(int socket);

//=======================================================================================================
//                      FUNCIONES DE CONEXION DEL CLIENTE

int conectar(char* ip_servidor, char* puertoServidor);

//=======================================================================================================
//                      FUNCIONES DE CONEXION DEL SERVIDOR

int abrir_conexion(char* puerto);
int aceptar_pedidos(int socket_servidor);

//=======================================================================================================
//                      FUNCIONES UTILES PARA LA COMUNICACION

int recibir_operacion(int socket_cliente);
t_buffer* recibir_buffer(int socket_cliente);
void enviar_paquete(int socket_conexion, int op_code, t_buffer* payload);
void enviar_codigo(int socket_conexion, int codigo);
bool esConexionExitosa(int socket_conexion);

#endif