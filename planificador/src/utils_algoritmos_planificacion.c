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

int enviar_a_ejecutar(t_pcb* proceso, t_contexto_planificador* ctx_comunicacion) {
    // BUG FIX: Serializacion correcta sin apuntar al stack
    t_buffer* buffer = buffer_create();
    buffer_add_int(buffer, proceso->pid); 
    buffer_add_contexto(buffer, proceso->ctx_ejeucion);

    for (int i = 0; i < 10; i++) {
        int socket_core = ctx_comunicacion->socket_cores[i];
        if (socket_core > 0) {
            enviar_paquete(socket_core, EJECUTAR_PROCESO, buffer);
            
            if (recibir_operacion(socket_core) == EJECUTANDO_PROCESO) {
                proceso->info_plani->estado_proceso_actual = ESTADO_EXEC;
                return socket_core; // Devolver el socket que esta ejecutando
            }
        }
    }
    // Si llegamos aca, no hay cores disponibles (mockeado por ahora retornando el ultimo)
    return ctx_comunicacion->socket_cores[0];
}

void desalojar_proceso(t_pcb* proceso, int socket_core, int* respuesta_desalojo) {
    // Bloquearse esperando que el Core devuelva el contexto
    int op_code = recibir_operacion(socket_core);
    *respuesta_desalojo = op_code;
    
    if (op_code == FIN_QUANTUM || op_code == FIN_PROCESO || op_code == LIBERAR_CONTEXTO_EJECUCION || op_code == PAGE_FAULT) {
        t_buffer* buffer = recibir_buffer(socket_core);
        t_buffer_reader* reader = buffer_reader_create(buffer);
        
        int jid_recibido = buffer_read_int(reader);
        if (jid_recibido != proceso->pid) {
            // Error de sincronizacion
        }
        
        t_contexto_ejecucion ctx = buffer_read_contexto(reader);
        *(proceso->ctx_ejeucion) = ctx; // Actualizar el PCB con el contexto devuelto!
        
        if (op_code == PAGE_FAULT) {
            proceso->pagina_fault_pendiente = buffer_read_int(reader);
            if (proceso->cantidadesDeDatos) proceso->cantidadesDeDatos->cantPagFault++;
        }
        
        buffer_reader_destroy(reader);
        buffer_destroy(buffer);
    }
}