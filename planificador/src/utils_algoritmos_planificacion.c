#include "utils_algoritmos_planificacion.h"

t_pcb* entregarProcesoAEjecutar(t_colas_a_planificar* colas) {
    t_pcb* proceso_a_ejecutar;
    while(queue_is_empty(colas->cola_ready)) {
        // [TODO] No hacer espera activa, usar semáforos
        usleep(1000); 
    }
    proceso_a_ejecutar = (t_pcb*)queue_pop(colas->cola_ready);
    return proceso_a_ejecutar;
}

void enviar_a_ejecutar(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion) {
    // BUG FIX: Serializacion correcta sin apuntar al stack
    t_buffer* buffer = buffer_create();
    buffer_add_int(buffer, proceso->pid); 
    // [TODO] Serializar resto del contexto_ejecucion cuando se implemente la red final

    // BUG FIX: Uso de i==9 en lugar de i=9
    for (int i = 0; i < 10; i++) {
        int socket_core = ctx_comunicacion->socket_cores[i];
        if (socket_core != 0) {
            enviar_paquete(socket_core, EJECUTAR_PROCESO, buffer);
            
            if (recibir_operacion(socket_core) == EJECUTANDO_PROCESO) {
                proceso->info_plani->estado_proceso_actual = ESTADO_EXEC;
                break; // Sale del for exitosamente
            }
            else if (i == 9 && recibir_operacion(socket_core) == CPU_OCUPADO) {
                i = -1; // Vuelve a intentar desde el core 0
            }
        }
    }
}

void desalojar_proceso(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion, int* respuesta_desalojo) {
    int64_t dif_time;
    temporal_stop(proceso->times->tiempo_estado_anterior);
    usleep(1500 * 1000); 
    temporal_stop(proceso->times->tiempo_estado_actual);
    dif_time = temporal_diff(proceso->times->tiempo_estado_actual, proceso->times->tiempo_estado_anterior);
    
    if (dif_time == 1500) {
        proceso->info_plani->estado_proceso_anterior = proceso->info_plani->estado_proceso_actual;
        proceso->info_plani->estado_proceso_actual = ESTADO_BLOCKED;
        proceso->info_plani->prioridad_proceso = 0;
        
        t_buffer* buf = buffer_create();
        enviar_paquete(ctx_comunicacion->socket_placa, FIN_QUANTUM, buf);
        *respuesta_desalojo = recibir_operacion(ctx_comunicacion->socket_placa);
    } 
}