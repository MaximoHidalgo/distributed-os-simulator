#ifndef CICLO_INSTRUCCION_H_
#define CICLO_INSTRUCCION_H_

#include <commons/string.h>
#include <commons/collections/list.h>
#include "estructuras_core.h"
#include "instrucciones.h"
#include <utils/sockets/sockets.h>

// Motivos de desalojo/interrupción locales
#define CONTINUAR_CICLO 0
#define DESALOJO_FIN_QUANTUM 1
#define DESALOJO_EXIT 2
#define DESALOJO_ERROR 3
#define DESALOJO_PAGE_FAULT 4
#define DESALOJO_SYSCALL_LOAD_BATCH 5
#define DESALOJO_SYSCALL_LABEL 6
#define DESALOJO_SYSCALL_REPORT 7
#define DESALOJO_SYSCALL_SAVE_CHECKPOINT 8
#define DESALOJO_SYSCALL_LOAD_CHECKPOINT 9
#define DESALOJO_SYSCALL_DELETE_CHECKPOINT 10

void ejecutar_ciclo_de_instruccion(t_job_actual* job, t_contexto_core* ctx);
char* fetch(t_job_actual* job, t_contexto_core* ctx);
t_instruccion* decode(char* instruccion_texto);
int execute(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx);
int chequear_interrupciones(t_contexto_core* ctx, uint32_t jid_actual);

#endif // CICLO_INSTRUCCION_H_