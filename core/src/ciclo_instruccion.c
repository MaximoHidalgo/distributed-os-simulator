#include "ciclo_instruccion.h"
#include <sys/socket.h>
#include <errno.h>
#include "mmu.h"
#include "core_client.h"

// -------------------------------------------------------------
// PRIVATE FUNCTIONS
// -------------------------------------------------------------

static void destruir_instruccion(t_instruccion* inst) {
    if (inst->identificador) free(inst->identificador);
    if (inst->parametro1) free(inst->parametro1);
    if (inst->parametro2) free(inst->parametro2);
    if (inst->parametro3) free(inst->parametro3);
    if (inst->parametro4) free(inst->parametro4);
    free(inst);
}

// -------------------------------------------------------------
// CICLO DE INSTRUCCION
// -------------------------------------------------------------

static const char* motivo_desalojo_a_string(int op_code) {
    switch (op_code) {
        case FIN_PROCESO:               return "FIN_PROCESO";
        case FIN_QUANTUM:               return "FIN_QUANTUM";
        case PAGE_FAULT:                return "PAGE_FAULT";
        case SYSCALL_LOAD_BATCH:        return "SYSCALL_LOAD_BATCH";
        case SYSCALL_LABEL:             return "SYSCALL_LABEL";
        case SYSCALL_REPORT:            return "SYSCALL_REPORT";
        case SYSCALL_SAVE_CHECKPOINT:   return "SYSCALL_SAVE_CHECKPOINT";
        case SYSCALL_LOAD_CHECKPOINT:   return "SYSCALL_LOAD_CHECKPOINT";
        case SYSCALL_DELETE_CHECKPOINT: return "SYSCALL_DELETE_CHECKPOINT";
        default:                        return "DESCONOCIDO";
    }
}

static void devolver_contexto_a_planificador(t_job_actual* job, t_contexto_core* ctx, int desalojar) {
    if (desalojar == DESALOJO_ERROR) return;

    int operacion_a_enviar = 0;
    if (desalojar == DESALOJO_EXIT) operacion_a_enviar = FIN_PROCESO;
    else if (desalojar == DESALOJO_FIN_QUANTUM) operacion_a_enviar = FIN_QUANTUM;
    else if (desalojar == DESALOJO_PAGE_FAULT) operacion_a_enviar = PAGE_FAULT;
    else if (desalojar == DESALOJO_SYSCALL_LOAD_BATCH) operacion_a_enviar = SYSCALL_LOAD_BATCH;
    else if (desalojar == DESALOJO_SYSCALL_LABEL) operacion_a_enviar = SYSCALL_LABEL;
    else if (desalojar == DESALOJO_SYSCALL_REPORT) operacion_a_enviar = SYSCALL_REPORT;
    else if (desalojar == DESALOJO_SYSCALL_SAVE_CHECKPOINT) operacion_a_enviar = SYSCALL_SAVE_CHECKPOINT;
    else if (desalojar == DESALOJO_SYSCALL_LOAD_CHECKPOINT) operacion_a_enviar = SYSCALL_LOAD_CHECKPOINT;
    else if (desalojar == DESALOJO_SYSCALL_DELETE_CHECKPOINT) operacion_a_enviar = SYSCALL_DELETE_CHECKPOINT;
    
    t_buffer* buffer = buffer_create();
    buffer_add_int(buffer, job->jid);
    buffer_add_contexto(buffer, job->ctx_ejecucion);
    
    if (desalojar == DESALOJO_PAGE_FAULT) {
        operacion_a_enviar = PAGE_FAULT;
        buffer_add_int(buffer, ctx->pagina_fault);
    } else if (desalojar == DESALOJO_SYSCALL_LOAD_BATCH || desalojar == DESALOJO_SYSCALL_LABEL || desalojar == DESALOJO_SYSCALL_REPORT || desalojar == DESALOJO_SYSCALL_SAVE_CHECKPOINT || desalojar == DESALOJO_SYSCALL_LOAD_CHECKPOINT) {
        buffer_add_string(buffer, job->syscall_param);
        int cant_fisicas = list_size(job->syscall_fisicas);
        buffer_add_int(buffer, cant_fisicas);
        for (int i = 0; i < cant_fisicas; i++) {
            t_traduccion_fisica* f = list_get(job->syscall_fisicas, i);
            buffer_add_int(buffer, f->dir_fisica);
            buffer_add_int(buffer, f->tam_a_leer);
        }
        list_destroy_and_destroy_elements(job->syscall_fisicas, free);
    } else if (desalojar == DESALOJO_SYSCALL_DELETE_CHECKPOINT) {
        buffer_add_string(buffer, job->syscall_param);
        buffer_add_int(buffer, 0); // cant_fisicas = 0
    }
    
    enviar_paquete(ctx->socket_planificador, operacion_a_enviar, buffer);
    buffer_destroy(buffer);
    
    log_info(ctx->logger, "Devolviendo contexto del JID %d al Planificador (Motivo: %s)",
             job->jid, motivo_desalojo_a_string(operacion_a_enviar));
}

void ejecutar_ciclo_de_instruccion(t_job_actual* job, t_contexto_core* ctx) {
    int desalojar = CONTINUAR_CICLO;
    ctx->interrupcion_quantum_pendiente = false;
    ctx->error_comunicacion = false;

    while (desalojar == CONTINUAR_CICLO && core_esta_ejecutando()) {

        /* 1. FETCH */ 
        char* instruccion_texto = fetch(job, ctx);
        if (instruccion_texto == NULL) {
            if (core_esta_ejecutando()) {
                log_error(ctx->logger, "Fetch falló para el JID %d. Abortando ejecucion.", job->jid);
            }
            desalojar = DESALOJO_ERROR;
            break;
        }

        /* 2. DECODE */
        t_instruccion* instruccion_decodificada = decode(instruccion_texto);
        
        /* 3. EXECUTE */
        ctx->paginas_lockeadas = false;
        ctx->error_comunicacion = false;
        uint32_t pc_previo = job->ctx_ejecucion->PC;
        int res_execute = execute(instruccion_decodificada, job, ctx);
        
        if (!core_esta_ejecutando() || ctx->error_comunicacion || res_execute == MMU_ERROR_COMUNICACION) {
            desalojar = DESALOJO_ERROR;
        } else if (res_execute == 1) {
            desalojar = DESALOJO_EXIT; // Asumimos que 1 devuelto por execute significa EXIT
        } else if (res_execute == MMU_PAGE_FAULT) {
            desalojar = DESALOJO_PAGE_FAULT;
        } else if (res_execute > 0) {
            desalojar = res_execute;  //para que entre DESALOJO_EXIT, DEALOJO_PAGE_FAULT,etc 
        }

         // Incrementamos el PC en instrucciones normales y en syscalls bloqueantes exitosas
        // (NO se incrementa en Page Fault, EXIT, Error o si JNZ ya modificó el PC)
        bool es_syscall_bloqueante = (desalojar >= DESALOJO_SYSCALL_LOAD_BATCH &&
                                      desalojar <= DESALOJO_SYSCALL_DELETE_CHECKPOINT);

        if ((desalojar == CONTINUAR_CICLO || es_syscall_bloqueante) && job->ctx_ejecucion->PC == pc_previo) {
            job->ctx_ejecucion->PC++;
        }

        /* 4. CHECK INTERRUPT */
        if (desalojar == CONTINUAR_CICLO) {
            if (!core_esta_ejecutando()) {
                desalojar = DESALOJO_ERROR;
            } else {
                int motivo_interrupcion = chequear_interrupciones(ctx, job->jid);
                if (motivo_interrupcion == FIN_QUANTUM) {
                    log_info(ctx->logger, "## JID: %d - Desalojado por fin de quantum", job->jid);
                    desalojar = DESALOJO_FIN_QUANTUM;
                } else if (motivo_interrupcion < 0) {
                    desalojar = DESALOJO_ERROR;
                }
            }
        }

        // Deslockeo de páginas en Placa (al finalizar con éxito o por Page Fault)
        // Solo deslockea el Core si NO es una syscall bloqueante que opera sobre memoria
        // y NO hubo error/cierre de comunicación (en cierre abrupto deslockea el Planificador)
        bool es_syscall_memoria = (desalojar == DESALOJO_SYSCALL_LOAD_BATCH ||
                                   desalojar == DESALOJO_SYSCALL_LABEL ||
                                   desalojar == DESALOJO_SYSCALL_REPORT ||
                                   desalojar == DESALOJO_SYSCALL_SAVE_CHECKPOINT ||
                                   desalojar == DESALOJO_SYSCALL_LOAD_CHECKPOINT);

        if (ctx->paginas_lockeadas && !es_syscall_memoria && desalojar != DESALOJO_ERROR) {
            t_buffer* buffer_deslock = buffer_create();
            buffer_add_int(buffer_deslock, job->jid);
            enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buffer_deslock);
            buffer_destroy(buffer_deslock);
        }
        ctx->paginas_lockeadas = false;

        // Limpiamos memoria de este ciclo
        free(instruccion_texto);
        destruir_instruccion(instruccion_decodificada);
    }

    if (!core_esta_ejecutando()) {
        desalojar = DESALOJO_ERROR;
    }

    devolver_contexto_a_planificador(job, ctx, desalojar);
}

char* fetch(t_job_actual* job, t_contexto_core* ctx) {
    log_info(ctx->logger, "## JID: %d - FETCH - Program Counter: %d", job->jid, job->ctx_ejecucion->PC);
    
    t_buffer* buffer = buffer_create();
    buffer_add_int(buffer, job->jid);
    buffer_add_int(buffer, job->ctx_ejecucion->PC);
    enviar_paquete(ctx->socket_placa, LEER_INSTRUCCION, buffer);
    buffer_destroy(buffer);
    
    int op_code = recibir_operacion(ctx->socket_placa);
    if (op_code == LEER_INSTRUCCION) {
        t_buffer* buffer_resp = recibir_buffer(ctx->socket_placa);
        if (buffer_resp == NULL) {
            ctx->error_comunicacion = true;
            return NULL;
        }
        t_buffer_reader* reader = buffer_reader_create(buffer_resp);
        char* instruccion = buffer_read_string(reader);
        buffer_reader_destroy(reader);
        buffer_destroy(buffer_resp);
        return instruccion;
    } else {
        ctx->error_comunicacion = true;
        if (core_esta_ejecutando()) {
            log_error(ctx->logger, "Error leyendo instruccion de la placa (JID %d, PC %d)", job->jid, job->ctx_ejecucion->PC);
        }
        return NULL;
    }
}

t_instruccion* decode(char* instruccion_texto) {
    t_instruccion* instruccion = malloc(sizeof(t_instruccion));
    
    char** inst_separada = string_split(instruccion_texto, " ");
    int arg_count = string_array_size(inst_separada);
    
    instruccion->identificador = arg_count > 0 ? string_duplicate(inst_separada[0]) : NULL;
    instruccion->parametro1 = arg_count > 1 ? string_duplicate(inst_separada[1]) : NULL;
    instruccion->parametro2 = arg_count > 2 ? string_duplicate(inst_separada[2]) : NULL;
    instruccion->parametro3 = arg_count > 3 ? string_duplicate(inst_separada[3]) : NULL;
    instruccion->parametro4 = arg_count > 4 ? string_duplicate(inst_separada[4]) : NULL;

    string_array_destroy(inst_separada);
    return instruccion;
}

int execute(t_instruccion* instruccion, t_job_actual* job, t_contexto_core* ctx) {
    log_info(ctx->logger, "## JID: %d - Ejecutando: %s - %s %s %s %s", 
             job->jid, 
             instruccion->identificador, 
             instruccion->parametro1 ? instruccion->parametro1 : "", 
             instruccion->parametro2 ? instruccion->parametro2 : "", 
             instruccion->parametro3 ? instruccion->parametro3 : "",
             instruccion->parametro4 ? instruccion->parametro4 : "");

    t_instruction *inst = instruction_get_by_name(instruccion->identificador);
    
    if (inst != NULL) {
        return inst->instr(instruccion, job, ctx);
    } else {
        log_error(ctx->logger, "Instrucción desconocida: %s", instruccion->identificador);
        return 1; // Forzamos salida
    }
}

int chequear_interrupciones(t_contexto_core* ctx, uint32_t jid_actual) {
    (void)jid_actual;
    if (ctx->interrupcion_quantum_pendiente) {
        ctx->interrupcion_quantum_pendiente = false;
        return FIN_QUANTUM;
    }

    int op_code_espiado;
    
    // Hacemos PEEK en el socket del planificador para ver si mandó una interrupción (sin bloquear)
    ssize_t bytes_recibidos = recv(ctx->socket_planificador, &op_code_espiado, sizeof(int), MSG_PEEK | MSG_DONTWAIT);

    if (bytes_recibidos == 0) {
        log_error(ctx->logger, "El Planificador se ha desconectado inesperadamente.");
        return -1;
    }
    
    if (bytes_recibidos < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0; // El socket está vacío, no hay interrupciones.
        } else {
            log_error(ctx->logger, "Error leyendo el socket del Planificador.");
            return -1; 
        }
    }

    // Si efectivamente hay un mensaje, lo consumimos
    int operacion = recibir_operacion(ctx->socket_planificador);
    
    if (operacion == FIN_QUANTUM) { 
        log_info(ctx->logger, "## Interrupción recibida"); // Log obligatorio
        return FIN_QUANTUM;
    }
    
    return 0;
}