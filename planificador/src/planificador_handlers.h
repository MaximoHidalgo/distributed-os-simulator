#ifndef PLANIFICADOR_HANDLERS_H_
#define PLANIFICADOR_HANDLERS_H_

#include "estructuras_planificador.h"

void manejar_fin_quantum(t_contexto_planificador* ctx, int socket_cliente, int core_id);
void manejar_fin_proceso(t_contexto_planificador* ctx, int socket_cliente, int core_id);
void manejar_page_fault(t_contexto_planificador* ctx, int socket_cliente, int core_id);
void manejar_syscalls_bloqueantes(t_contexto_planificador* ctx, int socket_cliente, int core_id, int op_code);
void manejar_init_job(t_contexto_planificador* ctx, int socket_cliente);
void manejar_alloc(t_contexto_planificador* ctx, int socket_cliente);
void manejar_free(t_contexto_planificador* ctx, int socket_cliente);

#endif
