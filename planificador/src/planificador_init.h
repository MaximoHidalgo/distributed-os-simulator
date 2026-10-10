#ifndef PLANIFICADOR_INIT_H_
#define PLANIFICADOR_INIT_H_

#include "estructuras_planificador.h"

void inicializar_entorno_planificador(t_contexto_planificador* ctx, char* config_path);
void planificador_cargar_configuracion(t_contexto_planificador* ctx, int argc, char* config_path);
void validar_y_cargar_configuracion(t_contexto_planificador* ctx, char* config_path);

#endif
