#ifndef UTILS_PLANIFICACION_H
#define UTILS_PLANIFICACION_H
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include "proceso.h"
#include "planificador_utils.h"
#include <commons/collections/queue.h>

typedef struct {
  t_queue* cola_ready;
  t_queue* cola_new;
  t_queue* cola_block;
} t_colas_a_planificar;

typedef struct {
  t_contexto_planificador* contexto_comunicacion;
  t_colas_a_planificar* colas;
} t_dataForPlanning;

typedef struct {
  int idProceso;
  t_contexto_ejecucion ctx_ejecucion;
} t_proceso_para_core;


t_pcb* entregarProcesoAEjecutar(t_colas_a_planificar* colas);
void enviar_a_ejecutar(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion);
void desalojar_proceso(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion, int* resp_desalojo);

#endif