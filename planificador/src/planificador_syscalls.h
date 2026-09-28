#ifndef PLANIFICADOR_SYSCALLS_H_
#define PLANIFICADOR_SYSCALLS_H_

#include "estructuras_planificador.h"

void* hilo_servicio_loader(void* arg);
void* hilo_servicio_labeler(void* arg);
void* hilo_servicio_logger(void* arg);
void* hilo_manejo_checkpoint(void* arg);
void* hilo_timer_quantum(void* arg);

#endif
