#include "utils_algoritmos_planificacion.h"

void atender_respuesta_desalojo(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion, int respuesta_desalojo) {
    switch (respuesta_desalojo) {
        case FIN_PROCESO:
            proceso->info_plani->estado_proceso_actual = ESTADO_EXIT;
            t_buffer* buffer1 = buffer_create();
            buffer_add_int(buffer1, proceso->pid);
            enviar_paquete(ctx_comunicacion->socket_placa, FINALIZAR_PROCESO, buffer1);
            break;
        case LIBERAR_CONTEXTO_EJECUCION:
            proceso->info_plani->estado_proceso_actual = ESTADO_BLOCKED;
            t_buffer* buffer2 = buffer_create();
            buffer_add_int(buffer2, proceso->pid);
            // BUG FIX: socket_cores[] tenia error de sintaxis, usamos el primer core conectado por ahora
            enviar_paquete(ctx_comunicacion->socket_cores[0], FINALIZAR_PROCESO, buffer2);
            break;
        default:
            log_info(ctx_comunicacion->logger, "OPERACION DESCONOCIDA.");
            log_info(ctx_comunicacion->logger, "Lugar del problema: recepcion de operacion luego de fin de quantum.");
            break;
    }
}

t_pcb* solicitar_siguiente_proceso() {
    return NULL;
}

void* planificador_round_robin(void* data_planificacion) {
    t_colas_a_planificar* procesos_en_cola = ((t_dataForPlanning*)data_planificacion)->colas;
    t_contexto_planificador* ctx_comunicacion = ((t_dataForPlanning*)data_planificacion)->contexto_comunicacion; 
    
    // BUG FIX: No usar malloc aca, el puntero se asigna desde la cola
    t_pcb* procesoAEjecutar = NULL;
    int respuesta_desalojo;
    
    while(true) {
        procesoAEjecutar = entregarProcesoAEjecutar(procesos_en_cola);
        int socket_core = enviar_a_ejecutar(procesoAEjecutar, ctx_comunicacion); 
        desalojar_proceso(procesoAEjecutar, socket_core, &respuesta_desalojo);
        atender_respuesta_desalojo(procesoAEjecutar, ctx_comunicacion, respuesta_desalojo);
    }
  
    return NULL;
}