#ifndef UTILS_HELLO_H_
#define UTILS_HELLO_H_

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdbool.h>

#include <commons/log.h>
#include <commons/config.h>
#include <utils/sockets/sockets.h>

/**
* @brief Imprime un saludo por consola
* @param quien Módulo desde donde se llama a la función
* @return No devuelve nada
*/
void saludar(char* quien);

//                        Configuraciones basicas
void preparacionConfig(t_config**, char*);
void preparacionLogger(t_config*, t_log**, char*);
void preparacionBasica_config_logger(t_config**, char*, t_log**, char*);

//                        Handshake
int realizar_handshake(int socket_conexion, int modulo_id, int id_opcional);
bool recibir_handshake(int socket_cliente, int* modulo_id, int* id_opcional);
void atender_respuesta_handshake(int respuesta_handshake, t_log* log_core, char* nameModulo);

#endif
