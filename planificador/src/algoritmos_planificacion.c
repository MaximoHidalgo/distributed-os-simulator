#include "utils_algoritmos_planificacion.h"



// int atender_respuesta_desalojo(t_pcb* proceso,t_contexto_comunicacion* ctx_comunicacion,int respuesta_desalojo){
//   switch (respuesta_desalojo)
//   {
//   case FIN_PROCESO:
//     *(proceso->info_plani->estado_proceso_actual)= ESTADO_EXIT;
//     t_buffer* buffer = buffer_create();
//     buffer_add_int(buffer,*(proceso->info_plani->id_proceso));
//     enviar_paquete(ctx_comunicacion->socket_placa,FINALIZAR_PROCESO,buffer);
//     break;
//   case LIBERAR_CONTEXTO_EJECUCION:
//     *(proceso->info_plani->estado_proceso_actual)= ESTADO_BLOCK;
//     t_buffer* buffer = buffer_create();
//     buffer_add_int(buffer,*(proceso->info_plani->id_proceso));
//     enviar_paquete(ctx_comunicacion->socket_cores[],FINALIZAR_PROCESO,buffer);
    
//     break;
//   default:
//     log_info(ctx_comunicacion->logger,"OPERACION DESCONOCIDA.");
//     log_info(ctx_comunicacion->logger,"Lugar del problema: recepcion de operacion luego de fin de quamtum.");
//     break;
//   }
// };
t_pcb* solicitar_siguiente_proceso();

// void* planificador_round_robin(void* data_planificacion){
//   t_colas_a_planificar* procesos_en_cola = ((t_dataForPlanning*)data_planificacion)->colas;
//   t_contexto_comunicacion *ctx_comunicacion = ((t_dataForPlanning*)data_planificacion)->contexto_comunicacion; 
//   t_pcb* procesoAEjecutar = malloc(sizeof(t_pcb));
//   int respuesta_desalojo;
//   while(true){
//     procesoAEjecutar = entregarProcesoAEjecutar(procesos_en_cola);
//     enviar_a_ejecutar(procesoAEjecutar,ctx_comunicacion); 
//     desalojar_proceso(procesoAEjecutar,ctx_comunicacion,&respuesta_desalojo);
//     atender_respuesta_desalojo(procesoAEjecutar,ctx_comunicacion,respuesta_desalojo);
//   }
  
//   return NULL;
// }