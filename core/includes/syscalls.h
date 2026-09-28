#ifndef SYSCALLS_H_
#define SYSCALLS_H_

#include "instrucciones.h"

// Definimos los handlers de las nuevas syscalls del TP
int syscall_alloc(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx);
int syscall_free(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx);
int syscall_init_job(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx);

// Syscalls Bloqueantes (Devuelven el contexto al planificador)
int syscall_load_batch(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx);
int syscall_label(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx);
int syscall_report(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx);
int syscall_save_checkpoint(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx);
int syscall_load_checkpoint(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx);
int syscall_delete_checkpoint(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx);

#endif // SYSCALLS_H_