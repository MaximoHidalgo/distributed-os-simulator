#ifndef CORE_UTILS_H_
#define CORE_UTILS_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <utils/sockets/sockets.h>
#include <utils/hello/hello.h>
#include <commons/log.h>
#include <commons/config.h>

#include "estructuras_core.h"

void inicializar_entorno_core(t_contexto_core* ctx, char* config_path, int id_core);
void conectar_con_servidores_core(t_contexto_core* ctx);
void iniciar_ciclo_y_esperar_fin(t_contexto_core* ctx);

#endif
