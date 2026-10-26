#include "planificador_proceso_inicial.h"
#include "planificador_server.h"
void iniciar_proceso_0(t_contexto_planificador* ctx, char* path_codigo){
  iniciar_planificacion(ctx, path_codigo);
  
}

void iniciar_planificacion(t_contexto_planificador* ctx, char*path_codigo){
  iniciar_comunicacion_con_placa(ctx, 0, path_codigo);
  iniciar_comunicacion_con_core(ctx);
}

void comunicar_a_Core_proceso_inicial(t_pcb_core proceso,t_contexto_planificador* ctx_comunicacion){
  t_buffer* buffer = buffer_create();
  buffer_add(buffer,&proceso,sizeof(t_pcb_core));
  enviar_paquete(ctx_comunicacion->socket_cores[0],ATENDER_PROCESO,buffer);
  buffer_destroy(buffer);
}

