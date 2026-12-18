#include "instrucciones.h"
#include "mmu.h"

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
    {"INIT_JOB", syscall_init_job},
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

int instr_noop(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    int repeticiones = 1;
    if (instruccion->parametro1 != NULL) {
        repeticiones = atoi(instruccion->parametro1);
    }
    
    for (int i = 1; i < repeticiones; i++) {
        log_info(ctx->logger, "## JID: %d - Ejecutando: NOOP -   ", job->jid);
    }
    
    return 0; // 0 significa continuar ciclo (no desalojar)
}

int instr_set(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    uint32_t valor = obtener_valor_parametro(job->ctx_ejecucion, instruccion->parametro2);
    asignar_valor_a_registro(job->ctx_ejecucion, instruccion->parametro1, valor);
    return 0;
}

int instr_sum(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    uint32_t destino_val = leer_registro(job->ctx_ejecucion, instruccion->parametro1);
    uint32_t origen_val = obtener_valor_parametro(job->ctx_ejecucion, instruccion->parametro2);
    asignar_valor_a_registro(job->ctx_ejecucion, instruccion->parametro1, destino_val + origen_val);
    return 0;
}

int instr_sub(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    uint32_t destino_val = leer_registro(job->ctx_ejecucion, instruccion->parametro1);
    uint32_t origen_val = obtener_valor_parametro(job->ctx_ejecucion, instruccion->parametro2);
    asignar_valor_a_registro(job->ctx_ejecucion, instruccion->parametro1, destino_val - origen_val);
    return 0;
}

int instr_jnz(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    uint32_t registro_val = leer_registro(job->ctx_ejecucion, instruccion->parametro1);

    if (registro_val != 0) {
        job->ctx_ejecucion->PC = obtener_valor_parametro(job->ctx_ejecucion, instruccion->parametro2);
    }
    return 0;
}

int instr_exit(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    // La syscall EXIT finaliza la ejecucion
    // El Core debera devolverle el contexto al Planificador con el motivo FIN_PROCESO
    // Esto se maneja en ciclo_instruccion rompiendo el ciclo.
    return 1; // 1 significa Desalojar (interrumpir ciclo de instruccion)
}

// -------------------------------------------------------------
// REDES NEURONALES (Fase 3 - Checkpoint 4)
// -------------------------------------------------------------

int instr_forward(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    log_debug(ctx->logger, "## JID: %d - Detalle FORWARD", job->jid);
    uint32_t dir_pesos = leer_registro(job->ctx_ejecucion, instruccion->parametro1);
    uint32_t dir_entradas = leer_registro(job->ctx_ejecucion, instruccion->parametro2);
    uint32_t dir_salida = leer_registro(job->ctx_ejecucion, instruccion->parametro3);
    
    uint32_t e1, e2;
    int res_mem = mmu_leer_memoria(ctx, job->jid, dir_pesos, sizeof(uint32_t), &e1);
    if (res_mem < 0) return res_mem;
    res_mem = mmu_leer_memoria(ctx, job->jid, dir_entradas, sizeof(uint32_t), &e2);
    if (res_mem < 0) return res_mem;
    
    uint32_t acumulador = leer_registro(job->ctx_ejecucion, instruccion->parametro4);
    uint32_t nuevo_acumulador = acumulador + (e1 * e2);
    uint32_t e3 = nuevo_acumulador;
    
    // Escribir en memoria ANTES de modificar los registros para que un Page Fault en dir_salida
    // permita re-ejecutar FORWARD de forma idempotente sin duplicar la suma en el acumulador.
    res_mem = mmu_escribir_memoria(ctx, job->jid, dir_salida, sizeof(uint32_t), &e3);
    if (res_mem < 0) return res_mem;

    asignar_valor_a_registro(job->ctx_ejecucion, "E1", e1);
    asignar_valor_a_registro(job->ctx_ejecucion, "E2", e2);
    asignar_valor_a_registro(job->ctx_ejecucion, "E3", e3);
    asignar_valor_a_registro(job->ctx_ejecucion, instruccion->parametro4, nuevo_acumulador);
    return 0;
}

int instr_backward(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    log_debug(ctx->logger, "## JID: %d - Detalle BACKWARD", job->jid);
    uint32_t dir_pesos = leer_registro(job->ctx_ejecucion, instruccion->parametro1);
    uint32_t dir_activaciones = leer_registro(job->ctx_ejecucion, instruccion->parametro2);
    uint32_t dir_gradientes = leer_registro(job->ctx_ejecucion, instruccion->parametro3);
    
    uint32_t e1, e2;
    int res_mem = mmu_leer_memoria(ctx, job->jid, dir_pesos, sizeof(uint32_t), &e1);
    if (res_mem < 0) return res_mem;
    res_mem = mmu_leer_memoria(ctx, job->jid, dir_activaciones, sizeof(uint32_t), &e2);
    if (res_mem < 0) return res_mem;
    
    uint32_t acumulador = leer_registro(job->ctx_ejecucion, instruccion->parametro4);
    uint32_t nuevo_acumulador = acumulador - (e1 * e2);
    uint32_t e3 = nuevo_acumulador;
    
    // Escribir en memoria ANTES de modificar los registros para garantizar idempotencia ante Page Fault.
    res_mem = mmu_escribir_memoria(ctx, job->jid, dir_gradientes, sizeof(uint32_t), &e3);
    if (res_mem < 0) return res_mem;

    asignar_valor_a_registro(job->ctx_ejecucion, "E1", e1);
    asignar_valor_a_registro(job->ctx_ejecucion, "E2", e2);
    asignar_valor_a_registro(job->ctx_ejecucion, "E3", e3);
    asignar_valor_a_registro(job->ctx_ejecucion, instruccion->parametro4, nuevo_acumulador);
    return 0;
}

int instr_update(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    log_debug(ctx->logger, "## JID: %d - Detalle UPDATE", job->jid);
    uint32_t dir_gradientes = leer_registro(job->ctx_ejecucion, instruccion->parametro1);
    uint32_t dir_estado = leer_registro(job->ctx_ejecucion, instruccion->parametro2);
    uint32_t dir_pesos = leer_registro(job->ctx_ejecucion, instruccion->parametro3);
    
    uint32_t e1, e2, e3;
    int res_mem = mmu_leer_memoria(ctx, job->jid, dir_gradientes, sizeof(uint32_t), &e1);
    if (res_mem < 0) return res_mem;
    res_mem = mmu_leer_memoria(ctx, job->jid, dir_estado, sizeof(uint32_t), &e2);
    if (res_mem < 0) return res_mem;
    res_mem = mmu_leer_memoria(ctx, job->jid, dir_pesos, sizeof(uint32_t), &e3);
    if (res_mem < 0) return res_mem;
    
    uint32_t nuevo_e2 = (e2 + e1) / 2;
    uint32_t nuevo_e3 = e3 - nuevo_e2;
    
    res_mem = mmu_escribir_memoria(ctx, job->jid, dir_estado, sizeof(uint32_t), &nuevo_e2);
    if (res_mem < 0) return res_mem;
    res_mem = mmu_escribir_memoria(ctx, job->jid, dir_pesos, sizeof(uint32_t), &nuevo_e3);
    if (res_mem < 0) return res_mem;

    asignar_valor_a_registro(job->ctx_ejecucion, "E1", e1);
    asignar_valor_a_registro(job->ctx_ejecucion, "E2", nuevo_e2);
    asignar_valor_a_registro(job->ctx_ejecucion, "E3", nuevo_e3);
    return 0;
}