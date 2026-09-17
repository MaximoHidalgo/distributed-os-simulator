#include "algoritmos_planificacion.h"


//clock->io->new
// void criterio_desempate(t_pcb*proceso){
//   int64_t dif_time_cambio_estado = temporal_diff(proceso->times->tiempo_estado_actual,proceso->times->tiempo_estado_anterior); 
//   if(dif_time_cambio_estado==1500) return proceso->; //1500 quamtum completo //consideracion: que viene de clock
//   else if(proceso->info_plani->estado_proceso_actual == ESTADO_BLOCK && dif_time_cambio_estado<1500) return 1; //consideracion: que viene de io
//   else return 2; //consideracion: que viene de new
// }

// void ordenar_cola_ready_para_desempatar(t_queue* cola_ready){

// }

t_pcb* entregarProcesoAEjecutar(t_colas_a_planificar*colas,t_contexto_ejecucion ctx_proceso){
  return (t_pcb*)queue_pop(colas->cola_ready);
};

void enviar_a_ejecutar(t_pcb* proceso,t_contexto_planificador ctx_comunicacion){
  t_buffer* buffer;
  t_proceso_para_core proceso_para_core;
  proceso_para_core.idProceso = proceso->info_plani->id_proceso;
  proceso_para_core.ctx_ejecucion = proceso->ctx_ejeucion;
  buffer->size = sizeof(int) + sizeof(proceso->ctx_ejeucion); //tamanio id proceso + tamanio contexto ejecucion
  buffer->stream = &proceso_para_core;

  for (int i = 0; i < 10; i++)
  {
    enviar_paquete(ctx_comunicacion.socket_cores[i],EJECUTAR_PROCESO,&proceso_para_core);
    if(recibir_operacion(ctx_comunicacion.socket_cores[i])==EJECUTANDO_PROCESO){
      proceso->info_plani->estado_proceso_actual = ESTADO_EXEC;
      i=10;
    }
    else if(i=9 && recibir_operacion(ctx_comunicacion.socket_cores[i])==CPU_OCUPADO) i=0;
  }
  
  
}
void realizar_espera_quantum(t_contexto_planificador* ctx_comunicacion, t_pcb* proceso){
  if(proceso)
}
void desalojar_proceso(t_pcb* proceso);
t_pcb* solicitar_siguiente_proceso();

void* planificador_round_robin(void* data_planificacion){
  t_colas_a_planificar* procesos_en_cola = ((t_dataForPlanning*)data_planificacion)->colas;
  t_contexto_planificador *ctx_comunicacion = ((t_dataForPlanning*)data_planificacion)->contexto_comunicacion; 
  t_pcb* procesoAEjecutar = malloc(sizeof(t_pcb));

  while(true){
    procesoAEjecutar = entregarProcesoAEjecutar(procesos_en_cola);
    enviar_a_ejecutar(procesoAEjecutar); 
    desalojar_proceso(procesoAEjecutar); 
    procesoAEjecutar = solicitar_siguiente_proceso();
  }
  
  return NULL;
}