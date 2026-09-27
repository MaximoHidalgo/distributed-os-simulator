#ifndef ALGORITMOS_PLANIFICACION_H
#define ALGORITMOS_PLANIFICACION_H
#include "utils_algoritmos_planificacion.h"

//            funciones para el plani Rounb robin
void criterio_desempate(t_pcb* proceso);
void realizar_espera_quantum(t_contexto_planificador* ctx_comunicacion, t_pcb* proceso);
void atender_respuesta_desalojo(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion, int respuesta_a_desalojar);


#endif