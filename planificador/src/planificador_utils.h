#ifndef PLANIFICADOR_UTILS_H_
#define PLANIFICADOR_UTILS_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <utils/sockets.h>
#include <utils/hello.h>
#include <commons/log.h>
#include <commons/config.h>

typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    int socket_placa;
    int socket_storage;
    int socket_cores[10];
} t_contexto_planificador;

void inicializar_entorno_planificador(t_contexto_planificador* ctx, char* config_path);
void conectar_con_servidores(t_contexto_planificador* ctx);
void iniciar_servidor_planificador(t_contexto_planificador* ctx);

#endif
