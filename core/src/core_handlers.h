#ifndef CORE_HANDLERS_H
#define CORE_HANDLERS_H

#include "estructuras_core.h"
#include <utils/sockets/sockets.h>

void procesar_ejecutar_proceso(t_contexto_core* ctx, int socket_planificador);
void procesar_mensaje_core(t_contexto_core* ctx, int socket_planificador);

#endif
