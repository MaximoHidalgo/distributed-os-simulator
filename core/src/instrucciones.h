#ifndef INSTRUCCIONES_H_
#define INSTRUCCIONES_H_

#include <commons/string.h>
#include "estructuras_core.h"
#include "ciclo_instruccion.h"
#include "registros.h"
#include "syscalls.h"
#include <math.h>
#include <unistd.h>
#include <stdlib.h>

// Definimos el tipo de puntero a función:
typedef int (*t_instr_handler)(t_instruccion*, t_job_actual*, t_contexto_core*);

// Definimos el struct
typedef struct {
    char* name;
    t_instr_handler instr; // El puntero a la función que la ejecuta
} t_instruction;


t_instruction *instruction_get_by_name(char *name);
int instr_noop(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx_core);
int instr_set(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx_core);
int instr_sum(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx_core);
int instr_sub(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx_core);
int instr_jnz(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx_core);
int instr_exit(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx_core);
int instr_forward(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx_core);
int instr_backward(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx_core);
int instr_update(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx_core);

#endif // INSTRUCCIONES_H_