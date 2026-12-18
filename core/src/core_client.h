#ifndef CORE_CLIENT_H
#define CORE_CLIENT_H

#include "estructuras_core.h"
#include <utils/sockets/sockets.h>
#include <stdbool.h>

void solicitar_cierre_core(void);
bool core_esta_ejecutando(void);
void iniciar_ciclo_y_esperar_fin(t_contexto_core* ctx);

#endif
