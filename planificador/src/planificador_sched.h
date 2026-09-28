#ifndef PLANIFICADOR_SCHED_H_
#define PLANIFICADOR_SCHED_H_

#include "estructuras_planificador.h"

void iniciar_hilos_planificadores(t_contexto_planificador* ctx);
void encolar_en_ready(t_contexto_planificador* ctx, t_pcb* pcb);
void ingresar_proceso_al_sistema(t_contexto_planificador* ctx, char* path);
void procesar_llegada(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion);
void planificador_corto_plazo(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion);
void planificar_segun_fifo(t_contexto_planificador* ctx);
void actualizar_estimacion_rafaga(t_contexto_planificador* ctx, t_pcb* pcb);
int obtener_codigo_de_algoritmo(char* tipo_algoritmo);
void imprimir_estadisticas_job(t_contexto_planificador* ctx, t_pcb* pcb);

#endif
