#ifndef PLACA_UTILS_H_
#define PLACA_UTILS_H_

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
    int socket_cores[10];
} t_contexto_placa;

void inicializar_entorno_placa(t_contexto_placa* ctx, char* config_path);
void iniciar_servidor_placa(t_contexto_placa* ctx);

#endif
