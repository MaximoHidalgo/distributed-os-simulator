#include "instrucciones.h"

// Tabla de despacho (Solo dejamos las del Checkpoint 2)
t_instruction INSTRUCTION_SET[] = {
    {"SET", instr_set},
    {"SUM", instr_sum},
    {"SUB", instr_sub},
    {"JNZ", instr_jnz},
    {"EXIT", instr_exit},
    {"NOOP", instr_noop},
    {"ALLOC", syscall_alloc},
    {"FREE", syscall_free},
    {"LOAD_BATCH", syscall_load_batch},
    {"LABEL", syscall_label},
    {"REPORT", syscall_report},
    {"SAVE_CHECKPOINT", syscall_save_checkpoint},
    {"LOAD_CHECKPOINT", syscall_load_checkpoint},
    {"DELETE_CHECKPOINT", syscall_delete_checkpoint},
    {"FORWARD", instr_forward},
    {"BACKWARD", instr_backward},
    {"UPDATE", instr_update},
    {NULL, NULL}
};

t_instruction *instruction_get_by_name(char *name) {
    for (uint8_t i = 0; INSTRUCTION_SET[i].name != NULL; i++) {
        if (string_equals_ignore_case(INSTRUCTION_SET[i].name, name)) {
            return &INSTRUCTION_SET[i];
        }
    }
    return NULL;
}

// -------------------------------------------------------------
// IMPLEMENTACIONES DE HANDLERS DE INSTRUCCIONES
// -------------------------------------------------------------

int instr_noop(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx) {
    int repeticiones = 1;
    if (instruccion->parametro1 != NULL) {
        repeticiones = atoi(instruccion->parametro1);
    }
    
    usleep(1000 * 100); // Retardo por instruccion (ajustar si hace falta)
    
    for (int i = 1; i < repeticiones; i++) {
        log_info(ctx->logger, "## JID: %d - Ejecutando: NOOP -   ", job->jid);
        usleep(1000 * 100);
    }
    
    return 0; // 0 significa continuar ciclo (no desalojar)
}

int instr_set(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx) {
    uint32_t valor = atoi(instruccion->parametro2);
    asignar_valor_a_registro(job->ctx_ejecucion, instruccion->parametro1, valor);
    return 0;
}

int instr_sum(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx) {
    uint32_t destino_val = leer_registro(job->ctx_ejecucion, instruccion->parametro1);
    uint32_t origen_val = leer_registro(job->ctx_ejecucion, instruccion->parametro2);
    asignar_valor_a_registro(job->ctx_ejecucion, instruccion->parametro1, destino_val + origen_val);
    return 0;
}

int instr_sub(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx) {
    uint32_t destino_val = leer_registro(job->ctx_ejecucion, instruccion->parametro1);
    uint32_t origen_val = leer_registro(job->ctx_ejecucion, instruccion->parametro2);
    asignar_valor_a_registro(job->ctx_ejecucion, instruccion->parametro1, destino_val - origen_val);
    return 0;
}

int instr_jnz(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx) {
    uint32_t registro_val = leer_registro(job->ctx_ejecucion, instruccion->parametro1);

    if (registro_val != 0) {
        job->ctx_ejecucion->PC = atoi(instruccion->parametro2);
    }
    return 0;
}

int instr_exit(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx) {
    // La syscall EXIT finaliza la ejecucion
    // El Core debera devolverle el contexto al Planificador con el motivo FIN_PROCESO
    // Esto se maneja en ciclo_instruccion rompiendo el ciclo.
    return 1; // 1 significa Desalojar (interrumpir ciclo de instruccion)
}

// -------------------------------------------------------------
// REDES NEURONALES (Fase 3 - Checkpoint 4)
// -------------------------------------------------------------

int instr_forward(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx) {
    log_info(ctx->logger, "## JID: %d - Ejecutando: FORWARD", job->jid);
    // [TODO] Implementar lógica matemática de IA
    return 0;
}

int instr_backward(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx) {
    log_info(ctx->logger, "## JID: %d - Ejecutando: BACKWARD", job->jid);
    // [TODO] Implementar lógica matemática de IA
    return 0;
}

int instr_update(t_instruccion* instruccion, t_job_actual* job, t_cpu_context* ctx) {
    log_info(ctx->logger, "## JID: %d - Ejecutando: UPDATE", job->jid);
    // [TODO] Implementar lógica matemática de IA
    return 0;
}