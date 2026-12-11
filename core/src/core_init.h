#ifndef CORE_INIT_H
#define CORE_INIT_H

#include "estructuras_core.h"
#include <utils/sockets/sockets.h>

void inicializar_entorno_core(t_contexto_core* ctx, char* config_path, int id_core);
void conectar_con_servidores_core(t_contexto_core* ctx);
void finalizar_entorno_core(t_contexto_core* ctx);

#endif
