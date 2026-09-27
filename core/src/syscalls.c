#include "syscalls.h"
#include "mmu.h"

// -------------------------------------------------------------
// SYSCALLS NO BLOQUEANTES (El Core espera respuesta síncrona del Planificador)
// -------------------------------------------------------------

int syscall_alloc(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    uint32_t tamanio = atoi(instr->parametro1);
    log_info(ctx->logger, "## JID: %d - Ejecutando: ALLOC - Tamaño: %d", job->jid, tamanio);
    
    // [TODO] Enviar peticion ALLOC al Planificador con el tamaño
    // Esperar respuesta. Si es OK -> return 0
    // Si es ERROR (Out of Memory) -> setear desalojo por OUT_OF_MEMORY y return 1
    
    return 0; // Provisto que sale bien
}

int syscall_free(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro1);
    log_info(ctx->logger, "## JID: %d - Ejecutando: FREE - Dir Logica: %d", job->jid, dir_logica);
    
    // [TODO] Enviar peticion FREE al Planificador con la direccion logica
    // Esperar respuesta (OK o ERROR).
    
    return 0; 
}

// -------------------------------------------------------------
// SYSCALLS BLOQUEANTES (El Core avisa al Planificador y Desaloja)
// -------------------------------------------------------------

static int desalojar_por_syscall(t_job_actual* job, t_contexto_core* ctx, char* log_msg) {
    log_info(ctx->logger, "## JID: %d - %s", job->jid, log_msg);
    // [TODO] Enviar contexto al planificador con el motivo de Syscall correspondiente
    return 1; // 1 forza el desalojo en ciclo_instruccion
}

int syscall_load_batch(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // LOAD_BATCH (NombreArchivo, RegistroBase, RegistroTamaño)
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro2);
    uint32_t size = leer_registro(job->ctx_ejecucion, instr->parametro3);
    uint32_t tam_pagina = 1024; // TODO: Mock
    
    t_list* fisicas = traducir_rango_logico(ctx, job->jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return 1; // Page fault
    
    list_destroy_and_destroy_elements(fisicas, free);
    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: LOAD_BATCH");
}

int syscall_label(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // LABEL (NombreEtiqueta)
    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: LABEL");
}

int syscall_report(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // REPORT (RegistroBase, RegistroTamaño)
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro1);
    uint32_t size = leer_registro(job->ctx_ejecucion, instr->parametro2);
    uint32_t tam_pagina = 1024; // TODO: Mock
    
    t_list* fisicas = traducir_rango_logico(ctx, job->jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return 1; // Page fault
    
    list_destroy_and_destroy_elements(fisicas, free);
    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: REPORT");
}

int syscall_save_checkpoint(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // SAVE_CHECKPOINT (ID, RegistroBase, RegistroTamaño)
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro2);
    uint32_t size = leer_registro(job->ctx_ejecucion, instr->parametro3);
    uint32_t tam_pagina = 1024; // TODO: Mock
    
    t_list* fisicas = traducir_rango_logico(ctx, job->jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return 1; // Page fault
    
    list_destroy_and_destroy_elements(fisicas, free);
    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: SAVE_CHECKPOINT");
}

int syscall_load_checkpoint(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // LOAD_CHECKPOINT (ID, RegistroBase, RegistroTamaño)
    uint32_t dir_logica = leer_registro(job->ctx_ejecucion, instr->parametro2);
    uint32_t size = leer_registro(job->ctx_ejecucion, instr->parametro3);
    uint32_t tam_pagina = 1024; // TODO: Mock
    
    t_list* fisicas = traducir_rango_logico(ctx, job->jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return 1; // Page fault
    
    list_destroy_and_destroy_elements(fisicas, free);
    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: LOAD_CHECKPOINT");
}

int syscall_delete_checkpoint(t_instruccion* instr, t_job_actual* job, t_contexto_core* ctx) {
    // DELETE_CHECKPOINT (ID)
    return desalojar_por_syscall(job, ctx, "Syscall Bloqueante: DELETE_CHECKPOINT");
}