#ifndef PLANIFICADOR_SCHED_INTERNALS_H
#define PLANIFICADOR_SCHED_INTERNALS_H

#include "estructuras_planificador.h"

t_pcb* crear_pcb(t_contexto_planificador* ctx, int pid);
t_pcb* seleccionar_proximo_ejecutar_unlocked(t_contexto_planificador* ctx);
int obtener_core_libre(t_contexto_planificador* ctx);
void* hilo_corto_plazo(void* arg);
void* hilo_largo_plazo(void* arg);
t_pcb* remover_de_cola_por_pid(t_list* cola, int pid);
void incrementar_syscall(t_contexto_planificador* ctx, int pid);
void incrementar_alloc(t_contexto_planificador* ctx, int pid, int tamanio);

#endif
