#ifndef CICLO_INSTRUCCION_H_
#define CICLO_INSTRUCCION_H_

#include <commons/string.h>
#include <commons/collections/list.h>
#include "estructuras_cpu.h"
#include "instrucciones.h"
#include "utils/sockets.h"

// Motivos de desalojo/interrupción locales
#define CONTINUAR_CICLO 0
#define DESALOJO_FIN_QUANTUM 1
#define DESALOJO_EXIT 2
#define DESALOJO_ERROR 3

void ejecutar_ciclo_de_instruccion(t_job_actual* job, t_cpu_context* ctx);
char* fetch(t_job_actual* job, t_cpu_context* ctx);
t_instruccion* decode(char* instruccion_texto);
int execute(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx);
int chequear_interrupciones(t_cpu_context* ctx, uint32_t jid_actual);

#endif // CICLO_INSTRUCCION_H_