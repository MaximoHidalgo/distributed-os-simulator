#ifndef STORAGE_UTILS_H_
#define STORAGE_UTILS_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

#include <commons/config.h>
#include <commons/log.h>

#include <utils/sockets/sockets.h>
#include <utils/hello/hello.h>

#include "filesystem.h"

typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    t_filesystem* filesystem;
} t_contexto_storage;

void inicializar_entorno_storage(t_contexto_storage* ctx, char* config_path);
void iniciar_servidor_storage(t_contexto_storage* ctx);

#endif