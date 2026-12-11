#ifndef PLANIFICADOR_CORE_H_
#define PLANIFICADOR_CORE_H_

#include "estructuras_planificador.h"

bool registrar_core(t_contexto_planificador* ctx, int core_id, int socket);
void desconectar_core(t_contexto_planificador* ctx, int core_id, int socket);
int obtener_core_libre(t_contexto_planificador* ctx);
bool enviar_paquete_a_core(t_contexto_planificador* ctx, int core_id, int codigo, t_buffer* buffer);
bool despachar_proceso_a_core(t_contexto_planificador* ctx, int core_id, int pid, t_buffer* buffer,uint64_t* out_dispatch_id);
void marcar_core_libre(t_contexto_planificador* ctx, int core_id);
void marcar_core_ejecutando(t_contexto_planificador* ctx, int core_id, int pid);
bool enviar_interrupcion_si_ejecutando(t_contexto_planificador* ctx, int core_id, int pid, int codigo, uint64_t dispatch_id);
void* atender_core(void* arg);

#endif
