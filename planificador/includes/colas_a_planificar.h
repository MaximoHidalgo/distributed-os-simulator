#ifndef COLAS_A_PLANIFICAR_H
#define COLAS_A_PLANIFICAR_H

#include <commons/collections/queue.h>

t_queue* cola_new;
t_queue* cola_ready;
t_queue* cola_exec; //nose si lo utilizare aun
t_queue* cola_block;
t_queue* cola_exit; //nose si lo utilizare aun

#endif