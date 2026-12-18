#include "core_handlers.h"
#include "ciclo_instruccion.h"

void procesar_ejecutar_proceso(t_contexto_core* ctx, int socket_planificador) {
    t_buffer* buffer = recibir_buffer(socket_planificador);
    if (buffer == NULL) return;
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int jid = buffer_read_int(reader);
    t_contexto_ejecucion ctx_ejecucion = buffer_read_contexto(reader);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);

    log_info(ctx->logger, "Iniciando ejecucion JID: %d con PC: %d", jid, ctx_ejecucion.PC);
    
    // enviar_codigo(socket_planificador, EJECUTANDO_PROCESO);

    t_job_actual job = {0};
    job.jid = jid;
    job.ctx_ejecucion = &ctx_ejecucion;

    ejecutar_ciclo_de_instruccion(&job, ctx);
}

void procesar_mensaje_core(t_contexto_core* ctx, int socket_planificador) {
    t_buffer* buffer = recibir_buffer(socket_planificador);
    if (buffer == NULL) return;
    t_buffer_reader* reader = buffer_reader_create(buffer);
    char* mensaje = buffer_read_string(reader);
    log_info(ctx->logger, "PLANIFICADOR DICE: %s", mensaje);
    free(mensaje);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}
