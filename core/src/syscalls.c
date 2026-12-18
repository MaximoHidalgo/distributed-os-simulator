#include "syscalls.h"
#include "mmu.h"
#include "core_client.h"

// -------------------------------------------------------------
// SYSCALLS NO BLOQUEANTES (El Core espera respuesta síncrona del Planificador)
// -------------------------------------------------------------

static int desalojar_por_syscall(t_job_actual* job, t_contexto_core* ctx, char* log_msg, int codigo_desalojo);

static int esperar_respuesta_planificador(t_contexto_core* ctx) {
    while (1) {
        int op_code = recibir_operacion(ctx->socket_planificador);
        if (op_code == FIN_QUANTUM) {
            log_info(ctx->logger, "## Interrupción recibida");
            ctx->interrupcion_quantum_pendiente = true;
            continue;
        }
        return op_code;
    }
}

int syscall_alloc(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    uint32_t tamanio = atoi(instr->parametro2);
    log_debug(ctx->logger, "## JID: %d - Syscall ALLOC - Tamaño: %d", job->jid, tamanio);
    
    t_buffer* buffer = buffer_create();
    buffer_add_int(buffer, job->jid);
    buffer_add_int(buffer, tamanio);
    enviar_paquete(ctx->socket_planificador, SYSCALL_ALLOC, buffer);
    buffer_destroy(buffer);
    
    int op_code = esperar_respuesta_planificador(ctx);
    if (op_code <= 0 || !core_esta_ejecutando()) {
        return DESALOJO_ERROR;
    }
    if (op_code == OPERACION_SYSCALL_ALLOC_EXITOSO) {
        t_buffer* resp = recibir_buffer(ctx->socket_planificador);
        t_buffer_reader* r = buffer_reader_create(resp);
        uint32_t dir_logica = buffer_read_int(r);
        buffer_reader_destroy(r);
        buffer_destroy(resp);
        
        asignar_valor_a_registro(job->ctx_ejecucion, instr->parametro1, dir_logica);
        return 0;
    } else if (op_code == OPERACION_SYSCALL_ALLOC_FALLIDO) {
        return desalojar_por_syscall(job, ctx, "Falta de Memoria", DESALOJO_EXIT);
    } else if (op_code == OPERACION_SYSCALL_ALLOC_ERROR_PROTOCOLO) {
        return desalojar_por_syscall(job, ctx, "Respuesta inválida del Planificador para ALLOC", DESALOJO_EXIT);
    } else {
        return desalojar_por_syscall(job, ctx, "Respuesta desconocida del Planificador para ALLOC", DESALOJO_EXIT);
    }
}

int syscall_free(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro1);
    log_debug(ctx->logger, "## JID: %d - Syscall FREE - Dir Logica: %d", job->jid, dir_logica);
    
    t_buffer* buffer = buffer_create();
    buffer_add_int(buffer, job->jid);
    buffer_add_int(buffer, dir_logica);
    enviar_paquete(ctx->socket_planificador, SYSCALL_FREE, buffer);
    buffer_destroy(buffer);
    
    int op_code = esperar_respuesta_planificador(ctx);
    if (op_code <= 0 || !core_esta_ejecutando()) {
        return DESALOJO_ERROR;
    }
    if (op_code == OPERACION_SYSCALL_FREE_EXITOSO) {
        t_buffer* resp = recibir_buffer(ctx->socket_planificador);
        buffer_destroy(resp);
    }
    
    return 0; 
}

int syscall_init_job(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    log_debug(ctx->logger, "## JID: %d - Syscall INIT_JOB - Archivo: %s", job->jid, instr->parametro1);
    
    t_buffer* buffer = buffer_create();
    buffer_add_int(buffer, job->jid); 
    buffer_add_string(buffer, instr->parametro1);
    enviar_paquete(ctx->socket_planificador, SYSCALL_INIT_JOB, buffer);
    buffer_destroy(buffer);

    int op_code = esperar_respuesta_planificador(ctx);
    if (op_code <= 0 || !core_esta_ejecutando()) {
        return DESALOJO_ERROR;
    }
    if (op_code != OPERACION_SYSCALL_INIT_JOB_EXITOSO) {
        log_error(ctx->logger, "Error al crear Job desde INIT_JOB");
    }

    return 0; // No bloquea al job original
}

// -------------------------------------------------------------
// SYSCALLS BLOQUEANTES (El Core avisa al Planificador y Desaloja)
// -------------------------------------------------------------

static int desalojar_por_syscall(t_job_actual* job, t_contexto_core* ctx, char* log_msg, int codigo_desalojo) {
    log_info(ctx->logger, "## JID: %d - %s", job->jid, log_msg);
    return codigo_desalojo; 
}

int syscall_load_batch(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // LOAD_BATCH (NombreArchivo, RegistroBase, RegistroTamaño)
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro2);
    uint32_t size = leer_registro(job->ctx_ejecucion, instr->parametro3);
    uint32_t tam_pagina = ctx->tam_pagina;
    
    t_list* fisicas = traducir_rango_logico(ctx, job->jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return (ctx->error_comunicacion || !core_esta_ejecutando()) ? DESALOJO_ERROR : DESALOJO_PAGE_FAULT;
    
    job->syscall_fisicas = fisicas;
    strncpy(job->syscall_param, instr->parametro1, 255);

    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: LOAD_BATCH", DESALOJO_SYSCALL_LOAD_BATCH);
}

int syscall_label(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // LABEL (RegistroBase, RegistroTamaño)
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro1);
    uint32_t size = leer_registro(job->ctx_ejecucion, instr->parametro2);
    uint32_t tam_pagina = ctx->tam_pagina;
    
    t_list* fisicas = traducir_rango_logico(ctx, job->jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return (ctx->error_comunicacion || !core_esta_ejecutando()) ? DESALOJO_ERROR : DESALOJO_PAGE_FAULT;
    
    job->syscall_fisicas = fisicas;
    job->syscall_param[0] = '\0'; // Not needed

    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: LABEL", DESALOJO_SYSCALL_LABEL);
}

int syscall_report(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // REPORT (RegistroBase, RegistroTamaño)
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro1);
    uint32_t size = leer_registro(job->ctx_ejecucion, instr->parametro2);
    uint32_t tam_pagina = ctx->tam_pagina;
    
    t_list* fisicas = traducir_rango_logico(ctx, job->jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return (ctx->error_comunicacion || !core_esta_ejecutando()) ? DESALOJO_ERROR : DESALOJO_PAGE_FAULT;
    
    job->syscall_fisicas = fisicas;
    job->syscall_param[0] = '\0';

    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: REPORT", DESALOJO_SYSCALL_REPORT);
}

int syscall_save_checkpoint(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // SAVE_CHECKPOINT (ID, RegistroBase, RegistroTamaño)
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro2);
    uint32_t size = leer_registro(job->ctx_ejecucion, instr->parametro3);
    uint32_t tam_pagina = ctx->tam_pagina;
    
    t_list* fisicas = traducir_rango_logico(ctx, job->jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return (ctx->error_comunicacion || !core_esta_ejecutando()) ? DESALOJO_ERROR : DESALOJO_PAGE_FAULT;
    
    job->syscall_fisicas = fisicas;
    strncpy(job->syscall_param, instr->parametro1, 255);
    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: SAVE_CHECKPOINT", DESALOJO_SYSCALL_SAVE_CHECKPOINT);
}

int syscall_load_checkpoint(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // LOAD_CHECKPOINT (ID, RegistroBase, RegistroTamaño)
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro2);
    uint32_t size = leer_registro(job->ctx_ejecucion, instr->parametro3);
    uint32_t tam_pagina = ctx->tam_pagina;
    
    t_list* fisicas = traducir_rango_logico(ctx, job->jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return (ctx->error_comunicacion || !core_esta_ejecutando()) ? DESALOJO_ERROR : DESALOJO_PAGE_FAULT;
    
    job->syscall_fisicas = fisicas;
    strncpy(job->syscall_param, instr->parametro1, 255);
    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: LOAD_CHECKPOINT", DESALOJO_SYSCALL_LOAD_CHECKPOINT);
}

int syscall_delete_checkpoint(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // DELETE_CHECKPOINT (ID)
    strncpy(job->syscall_param, instr->parametro1, 255);
    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: DELETE_CHECKPOINT", DESALOJO_SYSCALL_DELETE_CHECKPOINT);
}