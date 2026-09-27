#include "utils_algoritmos_planificacion.h"

t_pcb* entregarProcesoAEjecutar(t_colas_a_planificar*colas){
  t_pcb* proceso_a_ejecutar;
  while(queue_is_empty(colas->cola_ready)){} //espera activa
  proceso_a_ejecutar = (t_pcb*)queue_pop(colas->cola_ready);

  return proceso_a_ejecutar;
};

void enviar_a_ejecutar(t_pcb* proceso,t_contexto_comunicacion* ctx_comunicacion){
  t_buffer* buffer;
  t_proceso_para_core proceso_para_core;
  proceso_para_core.idProceso = proceso->info_plani->id_proceso;
  proceso_para_core.ctx_ejecucion = *proceso->ctx_ejeucion;
  buffer->size = sizeof(int) + sizeof(proceso->ctx_ejeucion); //tamanio id proceso + tamanio contexto ejecucion
  buffer->stream = &proceso_para_core;

  for (int i = 0; i < 10; i++)
  {//	list_get (t_list *self, int index)
    enviar_paquete(*(int*)list_get(ctx_comunicacion->socket_cores,i),EJECUTAR_PROCESO,buffer);
    
    if(recibir_operacion(*(int*)list_get(ctx_comunicacion->socket_cores,i))==EJECUTANDO_PROCESO){
      proceso->info_plani->estado_proceso_actual = ESTADO_EXEC;
          
      i=10;
    }
    else if(i=9 && recibir_operacion(*(int*)list_get(ctx_comunicacion->socket_cores,i))==CPU_OCUPADO) i=0;
  }
  
  
}

void desalojar_proceso(t_pcb* proceso,t_contexto_comunicacion* ctx_comunicacion,int* respuesta_desalojo){
  int64_t dif_time;
  temporal_stop(proceso->times->tiempo_estado_anterior);
  usleep(1500 * 1000); // 1500 ms -> microsegundos
  temporal_stop(proceso->times->tiempo_estado_actual);
  dif_time = temporal_diff(proceso->times->tiempo_estado_actual,proceso->times->tiempo_estado_anterior);
  if(dif_time==1500){
    *(proceso->info_plani->estado_proceso_anterior)=*(proceso->info_plani->estado_proceso_actual);
    *(proceso->info_plani->estado_proceso_actual)=ESTADO_BLOCK;
    *(proceso->info_plani->prioridad_proceso) = 0;
    enviar_codigo(ctx_comunicacion->socket_placa,FIN_QUANTUM);
    *respuesta_desalojo = recibir_operacion(ctx_comunicacion->socket_placa);
  } 
};