#ifndef ALGORITMOS_PLANIFICACION_H
#define ALGORITMOS_PLANIFICACION_H

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "proceso.h"
#include "planificador_utils.h"
#include <commons/collections/queue.h>
#include <commons/temporal.h>

typedef struct{
  t_contexto_planificador* contexto_comunicacion;
  t_colas_a_planificar* colas;
} t_dataForPlanning;

typedef struct 
{
  t_queue* cola_ready;
  t_queue* cola_new;
  t_queue* cola_block;
} t_colas_a_planificar;

typedef struct {
  int idProceso;
  t_contexto_ejecucion ctx_ejecucion;
} t_proceso_para_core;


//            funciones para el plani Rounb robin

void criterio_desempate(t_pcb* proceso);
t_pcb* entregarProcesoAEjecutar(t_colas_a_planificar*colas);
void enviar_a_ejecutar(t_pcb* proceso,t_contexto_planificador*ctx_comunicacion);
void realizar_espera_quantum(t_contexto_planificador* ctx_comunicacion,t_pcb*proceso);
void desalojar_proceso(t_pcb* proceso);
t_pcb* solicitar_siguiente_proceso();

#endif