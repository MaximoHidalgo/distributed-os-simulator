#ifndef PLANIFICADOR_SCHED_INTERNALS_H
#define PLANIFICADOR_SCHED_INTERNALS_H

#include "estructuras_planificador.h"

t_pcb* seleccionar_proximo_ejecutar_unlocked(t_contexto_planificador* ctx);
#include "proceso.h"

void* hilo_corto_plazo(void* arg);
void* hilo_largo_plazo(void* arg);

#endif
