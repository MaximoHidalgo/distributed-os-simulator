#ifndef STORAGE_UTILS_H_
#define STORAGE_UTILS_H_

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include <commons/config.h>
#include <commons/log.h>

#include <utils/sockets/sockets.h>
#include <utils/hello/hello.h>

#include "filesystem.h"
#include "journal.h"

typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    t_filesystem* filesystem;
    t_journal* journal;
} t_contexto_storage;

void inicializar_entorno_storage(
    t_contexto_storage* ctx,
    char* config_path
);

void iniciar_servidor_storage(
    t_contexto_storage* ctx
);

void solicitar_cierre_storage(void);

void finalizar_entorno_storage(
    t_contexto_storage* ctx
);

#endif