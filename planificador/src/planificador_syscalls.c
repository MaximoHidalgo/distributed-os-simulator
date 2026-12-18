#include "planificador_syscalls.h"
#include "planificador_sched.h"
#include "planificador_core.h"
#include <sys/stat.h>

static void asegurar_directorio_padre(const char* filepath) {
    if (filepath == NULL) return;
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", filepath);
    char* last_slash = strrchr(tmp, '/');
    if (last_slash == NULL || last_slash == tmp) return;
    *last_slash = '\0';
    for (char* p = tmp + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0775);
            *p = '/';
        }
    }
    mkdir(tmp, 0775);
}
void* hilo_servicio_loader(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;
    char* path_datos = config_get_string_value(ctx->config, "PATH_DATOS");
    int retardo_loader = config_get_int_value(ctx->config, "RETARDO_LOADER");

    while (ctx->ejecutando) {
        sem_wait(&ctx->sem_loader);
        if (!ctx->ejecutando) break;
        
        pthread_mutex_lock(&ctx->m_loader);
        t_syscall_args* args = list_is_empty(ctx->cola_loader) ? NULL : list_remove(ctx->cola_loader, 0);
        pthread_mutex_unlock(&ctx->m_loader);
        
        if (args) {
            log_info(ctx->logger, "## (%d) inicia LOAD_BATCH", args->pcb->pid);
            
            char full_path[512];
            snprintf(full_path, sizeof(full_path), "%s/%s", path_datos, args->param);
            
            usleep(retardo_loader * 1000);
            
            FILE* f = fopen(full_path, "r");
            if (f) {
                int size_total = 0;
                for (int i=0; i<list_size(args->fisicas); i++) {
                    t_traduccion_fisica* tf = list_get(args->fisicas, i);
                    size_total += tf->tam_a_leer;
                }
                
                void* buffer = calloc(1, size_total > 0 ? size_total : 1);
                if (size_total > 0) {
                    fread(buffer, 1, size_total, f);
                }
                fclose(f);
                
                pthread_mutex_lock(&ctx->m_placa_sync);
                t_buffer* buf = buffer_create();
                buffer_add_int(buf, args->pcb->pid);
                buffer_add_int(buf, list_size(args->fisicas));
                
                int offset = 0;
                for (int i=0; i<list_size(args->fisicas); i++) {
                    t_traduccion_fisica* tf = list_get(args->fisicas, i);
                    buffer_add_int(buf, tf->dir_fisica);
                    buffer_add_int(buf, tf->tam_a_leer);
                    buffer_add_stream(buf, (char*)buffer + offset, tf->tam_a_leer);
                    log_info(ctx->logger, "## (%d) - Escritura - Dirección Física: %d - Tamaño: %d",
                             args->pcb->pid, tf->dir_fisica, tf->tam_a_leer);
                    offset += tf->tam_a_leer;
                }
                
                enviar_paquete(ctx->socket_placa, ESCRIBIR_MEMORIA, buf);
                buffer_destroy(buf);
                
                if (recibir_operacion(ctx->socket_placa) > 0) {
                    t_buffer* resp = recibir_buffer(ctx->socket_placa);
                    buffer_destroy(resp);
                }
                pthread_mutex_unlock(&ctx->m_placa_sync);
                free(buffer);
            } else {
                log_error(ctx->logger, "No se pudo abrir el archivo %s", full_path);
            }
            
            // Enviar deslockeo a Placa
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf_deslock = buffer_create();
            buffer_add_int(buf_deslock, args->pcb->pid);
            enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
            buffer_destroy(buf_deslock);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            log_info(ctx->logger, "## (%d) - Deslockeo de páginas", args->pcb->pid);
            
            pthread_mutex_lock(&ctx->m_blocked);
            list_remove_element(ctx->cola_blocked, args->pcb);
            pthread_mutex_unlock(&ctx->m_blocked);

            encolar_en_ready(ctx, args->pcb);
            log_info(ctx->logger, "## (%d) finalizó LOAD_BATCH y pasa a READY", args->pcb->pid);

            free(args->param);
            list_destroy_and_destroy_elements(args->fisicas, free);
            free(args);
        }
    }
    return NULL;
}

void* hilo_servicio_labeler(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;

    while (ctx->ejecutando) {
        sem_wait(&ctx->sem_labeler);
        if (!ctx->ejecutando) break;
        
        pthread_mutex_lock(&ctx->m_labeler);
        t_syscall_args* args = list_is_empty(ctx->cola_labeler) ? NULL : list_remove(ctx->cola_labeler, 0);
        pthread_mutex_unlock(&ctx->m_labeler);
        
        if (args) {
            log_info(ctx->logger, "## (%d) inicia LABEL", args->pcb->pid);
            
            int size_total = 0;
            for (int i=0; i<list_size(args->fisicas); i++) {
                t_traduccion_fisica* tf = list_get(args->fisicas, i);
                size_total += tf->tam_a_leer;
            }
            log_info(ctx->logger, "## (%d) - Ingrese %d caracteres:", args->pcb->pid, size_total);
            fflush(stdout);
            char* input = calloc(1, size_total + 256);
            if (fgets(input, size_total + 256, stdin)) {
                input[strcspn(input, "\r\n")] = 0;
            }
            
            // Pad or truncate
            void* buffer = calloc(1, size_total > 0 ? size_total : 1);
            int copy_len = strlen(input);
            if (copy_len > size_total) copy_len = size_total;
            if (copy_len > 0) memcpy(buffer, input, copy_len);
            free(input);
            
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf = buffer_create();
            buffer_add_int(buf, args->pcb->pid);
            buffer_add_int(buf, list_size(args->fisicas));
            
            int offset = 0;
            for (int i=0; i<list_size(args->fisicas); i++) {
                t_traduccion_fisica* tf = list_get(args->fisicas, i);
                buffer_add_int(buf, tf->dir_fisica);
                buffer_add_int(buf, tf->tam_a_leer);
                buffer_add_stream(buf, (char*)buffer + offset, tf->tam_a_leer);
                log_info(ctx->logger, "## (%d) - Escritura - Dirección Física: %d - Tamaño: %d",
                         args->pcb->pid, tf->dir_fisica, tf->tam_a_leer);
                offset += tf->tam_a_leer;
            }
            
            enviar_paquete(ctx->socket_placa, ESCRIBIR_MEMORIA, buf);
            buffer_destroy(buf);
            
            if (recibir_operacion(ctx->socket_placa) > 0) {
                t_buffer* resp = recibir_buffer(ctx->socket_placa);
                buffer_destroy(resp);
            }
            pthread_mutex_unlock(&ctx->m_placa_sync);
            
            free(buffer);
            
            // Enviar deslockeo a Placa
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf_deslock = buffer_create();
            buffer_add_int(buf_deslock, args->pcb->pid);
            enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
            buffer_destroy(buf_deslock);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            log_info(ctx->logger, "## (%d) - Deslockeo de páginas", args->pcb->pid);
            
            pthread_mutex_lock(&ctx->m_blocked);
            list_remove_element(ctx->cola_blocked, args->pcb);
            pthread_mutex_unlock(&ctx->m_blocked);

            encolar_en_ready(ctx, args->pcb);
            log_info(ctx->logger, "## (%d) finalizó LABEL y pasa a READY", args->pcb->pid);

            free(args->param);
            list_destroy_and_destroy_elements(args->fisicas, free);
            free(args);
        }
    }
    return NULL;
}

void* hilo_servicio_logger(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;
    char* path_reportes = config_get_string_value(ctx->config, "PATH_REPORTES");

    while (ctx->ejecutando) {
        sem_wait(&ctx->sem_logger);
        if (!ctx->ejecutando) break;
        
        pthread_mutex_lock(&ctx->m_logger);
        t_syscall_args* args = list_is_empty(ctx->cola_logger) ? NULL : list_remove(ctx->cola_logger, 0);
        pthread_mutex_unlock(&ctx->m_logger);
        
        if (args) {
            log_info(ctx->logger, "## (%d) inicia REPORT", args->pcb->pid);
            
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf = buffer_create();
            buffer_add_int(buf, args->pcb->pid);
            buffer_add_int(buf, list_size(args->fisicas));
            for (int i=0; i<list_size(args->fisicas); i++) {
                t_traduccion_fisica* tf = list_get(args->fisicas, i);
                buffer_add_int(buf, tf->dir_fisica);
                buffer_add_int(buf, tf->tam_a_leer);
                log_info(ctx->logger, "## (%d) - Lectura - Dirección Física: %d - Tamaño: %d",
                         args->pcb->pid, tf->dir_fisica, tf->tam_a_leer);
            }
            
            enviar_paquete(ctx->socket_placa, LEER_MEMORIA, buf);
            buffer_destroy(buf);
            
            int op_placa = recibir_operacion(ctx->socket_placa);
            int total_leido = 0;
            void* datos = NULL;
            if (op_placa == LEER_MEMORIA) {
                t_buffer* resp = recibir_buffer(ctx->socket_placa);
                t_buffer_reader* r = buffer_reader_create(resp);
                total_leido = buffer_read_int(r);
                if (total_leido > 0) {
                    datos = buffer_read_stream(r, total_leido);
                }
                buffer_reader_destroy(r);
                buffer_destroy(resp);
            }
            pthread_mutex_unlock(&ctx->m_placa_sync);
            
            asegurar_directorio_padre(path_reportes);
            FILE* f = fopen(path_reportes, "a");
            if (f) {
                fprintf(f, "## (%d) - ", args->pcb->pid);
                unsigned char* ptr = (unsigned char*)datos;
                for (int i=0; i<total_leido && ptr != NULL; i++) {
                    fprintf(f, "%02X ", ptr[i]);
                }
                fprintf(f, "\n");
                fclose(f);
            } else {
                log_error(ctx->logger, "No se pudo abrir el archivo %s", path_reportes);
            }
            free(datos);
            
            // Enviar deslockeo a Placa
            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf_deslock = buffer_create();
            buffer_add_int(buf_deslock, args->pcb->pid);
            enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
            buffer_destroy(buf_deslock);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            log_info(ctx->logger, "## (%d) - Deslockeo de páginas", args->pcb->pid);
            
            pthread_mutex_lock(&ctx->m_blocked);
            list_remove_element(ctx->cola_blocked, args->pcb);
            pthread_mutex_unlock(&ctx->m_blocked);

            encolar_en_ready(ctx, args->pcb);
            log_info(ctx->logger, "## (%d) finalizó REPORT y pasa a READY", args->pcb->pid);

            free(args->param);
            list_destroy_and_destroy_elements(args->fisicas, free);
            free(args);
        }
    }
    return NULL;
}

static char* extraer_detalle_error_storage(t_buffer* resp_st, const char* fallback) {
    if (resp_st != NULL && resp_st->size >= (int)sizeof(int)) {
        t_buffer_reader* reader = buffer_reader_create(resp_st);
        char* detalle = buffer_read_string(reader);
        buffer_reader_destroy(reader);
        if (detalle != NULL && detalle[0] != '\0') {
            return detalle;
        }
        free(detalle);
    }
    return strdup(fallback);
}

void* hilo_manejo_checkpoint(void* arg) {
    t_syscall_args* args = (t_syscall_args*)arg;
    t_contexto_planificador* ctx = args->ctx;
    t_pcb* pcb = args->pcb;
    bool finalizar_job = false;
    const char* motivo_error = "ERROR_STORAGE";
    const char* nombre_servicio = "CHECKPOINT";

    if (args->operacion == SYSCALL_SAVE_CHECKPOINT) {
        nombre_servicio = "SAVE_CHECKPOINT";
        log_info(ctx->logger, "## (%d) inicia SAVE_CHECKPOINT", pcb->pid);

        // 1. Leer memoria desde Placa
        pthread_mutex_lock(&ctx->m_placa_sync);
        t_buffer* buf_leer = buffer_create();
        buffer_add_int(buf_leer, pcb->pid);
        buffer_add_int(buf_leer, list_size(args->fisicas));
        for (int i = 0; i < list_size(args->fisicas); i++) {
            t_traduccion_fisica* tf = list_get(args->fisicas, i);
            buffer_add_int(buf_leer, tf->dir_fisica);
            buffer_add_int(buf_leer, tf->tam_a_leer);
            log_info(ctx->logger, "## (%d) - Lectura - Dirección Física: %d - Tamaño: %d",
                     pcb->pid, tf->dir_fisica, tf->tam_a_leer);
        }
        enviar_paquete(ctx->socket_placa, LEER_MEMORIA, buf_leer);
        buffer_destroy(buf_leer);

        int op_placa = recibir_operacion(ctx->socket_placa);
        int total_leido = 0;
        void* datos = NULL;
        if (op_placa == LEER_MEMORIA) {
            t_buffer* resp_placa = recibir_buffer(ctx->socket_placa);
            t_buffer_reader* rp = buffer_reader_create(resp_placa);
            total_leido = buffer_read_int(rp);
            if (total_leido > 0) {
                datos = buffer_read_stream(rp, total_leido);
            }
            buffer_reader_destroy(rp);
            buffer_destroy(resp_placa);
        }
        pthread_mutex_unlock(&ctx->m_placa_sync);

        // 2. Enviar checkpoint a Storage
        pthread_mutex_lock(&ctx->m_storage_sync);
        t_buffer* buf_st = buffer_create();
        buffer_add_string(buf_st, args->param);
        buffer_add_int(buf_st, total_leido);
        if (total_leido > 0 && datos != NULL) {
            buffer_add_stream(buf_st, datos, total_leido);
        }
        enviar_paquete(ctx->socket_storage, GUARDAR_CHECKPOINT, buf_st);
        buffer_destroy(buf_st);

        int op_st = recibir_operacion(ctx->socket_storage);
        char* detalle_err = NULL;
        if (op_st > 0) {
            t_buffer* resp_st = recibir_buffer(ctx->socket_storage);
            if (op_st != CHECKPOINT_OK) {
                detalle_err = extraer_detalle_error_storage(resp_st, "Error al guardar checkpoint en Storage");
            }
            buffer_destroy(resp_st);
        } else {
            detalle_err = strdup("Desconexión de Storage");
        }
        pthread_mutex_unlock(&ctx->m_storage_sync);

        free(datos);
        if (op_st == CHECKPOINT_OK) {
            log_info(ctx->logger, "## (%d) - SAVE_CHECKPOINT '%s' guardado exitosamente (%d bytes)", pcb->pid, args->param, total_leido);
        } else {
            if (op_st <= 0) {
                log_error(ctx->logger, "## (%d) - Error en SAVE_CHECKPOINT '%s': %s - Se finaliza el Job",
                          pcb->pid, args->param, detalle_err);
            } else {
                log_warning(ctx->logger, "## (%d) - Error en SAVE_CHECKPOINT '%s': %s - Se finaliza el Job",
                            pcb->pid, args->param, detalle_err);
            }
            finalizar_job = true;
            if (op_st <= 0) {
                motivo_error = "ERROR_CONEXION_STORAGE";
            } else if (strstr(detalle_err, "FAT") != NULL) {
                motivo_error = "STORAGE_SIN_ESPACIO_FAT";
            } else if (strstr(detalle_err, "Directorio") != NULL) {
                motivo_error = "STORAGE_DIRECTORIO_LLENO";
            } else {
                motivo_error = "ERROR_STORAGE_SAVE";
            }
        }
        free(detalle_err);
    } else if (args->operacion == SYSCALL_LOAD_CHECKPOINT) {
        nombre_servicio = "LOAD_CHECKPOINT";
        log_info(ctx->logger, "## (%d) inicia LOAD_CHECKPOINT", pcb->pid);

        // 1. Solicitar checkpoint a Storage
        pthread_mutex_lock(&ctx->m_storage_sync);
        t_buffer* buf_st = buffer_create();
        buffer_add_string(buf_st, args->param);
        enviar_paquete(ctx->socket_storage, CARGAR_CHECKPOINT, buf_st);
        buffer_destroy(buf_st);

        int op_st = recibir_operacion(ctx->socket_storage);
        int tam_checkpoint = 0;
        void* datos_st = NULL;
        char* detalle_err = NULL;
        if (op_st > 0) {
            t_buffer* resp_st = recibir_buffer(ctx->socket_storage);
            if (op_st == CHECKPOINT_OK && resp_st->size >= (int)sizeof(int)) {
                t_buffer_reader* rs = buffer_reader_create(resp_st);
                tam_checkpoint = buffer_read_int(rs);
                if (tam_checkpoint > 0) {
                    datos_st = buffer_read_stream(rs, tam_checkpoint);
                }
                buffer_reader_destroy(rs);
            } else if (op_st != CHECKPOINT_OK) {
                detalle_err = extraer_detalle_error_storage(resp_st, "Checkpoint inexistente");
            }
            buffer_destroy(resp_st);
        } else {
            detalle_err = strdup("Desconexión de Storage");
        }
        pthread_mutex_unlock(&ctx->m_storage_sync);

        // 2. Si Storage devolvió OK, escribir los datos en Placa
        if (op_st == CHECKPOINT_OK) {
            int size_total = 0;
            for (int i = 0; i < list_size(args->fisicas); i++) {
                t_traduccion_fisica* tf = list_get(args->fisicas, i);
                size_total += tf->tam_a_leer;
            }
            void* buffer_mem = calloc(1, size_total > 0 ? size_total : 1);
            if (datos_st != NULL && tam_checkpoint > 0 && size_total > 0) {
                int copiar = tam_checkpoint < size_total ? tam_checkpoint : size_total;
                memcpy(buffer_mem, datos_st, copiar);
            }

            pthread_mutex_lock(&ctx->m_placa_sync);
            t_buffer* buf_esc = buffer_create();
            buffer_add_int(buf_esc, pcb->pid);
            buffer_add_int(buf_esc, list_size(args->fisicas));
            int offset = 0;
            for (int i = 0; i < list_size(args->fisicas); i++) {
                t_traduccion_fisica* tf = list_get(args->fisicas, i);
                buffer_add_int(buf_esc, tf->dir_fisica);
                buffer_add_int(buf_esc, tf->tam_a_leer);
                buffer_add_stream(buf_esc, (char*)buffer_mem + offset, tf->tam_a_leer);
                log_info(ctx->logger, "## (%d) - Escritura - Dirección Física: %d - Tamaño: %d",
                         pcb->pid, tf->dir_fisica, tf->tam_a_leer);
                offset += tf->tam_a_leer;
            }
            enviar_paquete(ctx->socket_placa, ESCRIBIR_MEMORIA, buf_esc);
            buffer_destroy(buf_esc);

            if (recibir_operacion(ctx->socket_placa) > 0) {
                t_buffer* resp_p = recibir_buffer(ctx->socket_placa);
                buffer_destroy(resp_p);
            }
            pthread_mutex_unlock(&ctx->m_placa_sync);

            free(buffer_mem);
            log_info(ctx->logger, "## (%d) - LOAD_CHECKPOINT '%s' cargado exitosamente (%d bytes)", pcb->pid, args->param, tam_checkpoint);
        } else {
            if (op_st <= 0) {
                log_error(ctx->logger, "## (%d) - Error en LOAD_CHECKPOINT '%s': %s - Se finaliza el Job",
                          pcb->pid, args->param, detalle_err);
            } else {
                log_warning(ctx->logger, "## (%d) - Error en LOAD_CHECKPOINT '%s': %s - Se finaliza el Job",
                            pcb->pid, args->param, detalle_err);
            }
            finalizar_job = true;
            motivo_error = (op_st <= 0) ? "ERROR_CONEXION_STORAGE" : "CHECKPOINT_INEXISTENTE";
        }
        free(detalle_err);
        free(datos_st);
    } else if (args->operacion == SYSCALL_DELETE_CHECKPOINT) {
        nombre_servicio = "DELETE_CHECKPOINT";
        log_info(ctx->logger, "## (%d) inicia DELETE_CHECKPOINT", pcb->pid);

        pthread_mutex_lock(&ctx->m_storage_sync);
        t_buffer* buf_st = buffer_create();
        buffer_add_string(buf_st, args->param);
        enviar_paquete(ctx->socket_storage, ELIMINAR_CHECKPOINT, buf_st);
        buffer_destroy(buf_st);

        int op_st = recibir_operacion(ctx->socket_storage);
        char* detalle_err = NULL;
        if (op_st > 0) {
            t_buffer* resp_st = recibir_buffer(ctx->socket_storage);
            if (op_st != CHECKPOINT_OK) {
                detalle_err = extraer_detalle_error_storage(resp_st, "Checkpoint inexistente");
            }
            buffer_destroy(resp_st);
        } else {
            detalle_err = strdup("Desconexión de Storage");
        }
        pthread_mutex_unlock(&ctx->m_storage_sync);

        if (op_st == CHECKPOINT_OK) {
            log_info(ctx->logger, "## (%d) - DELETE_CHECKPOINT '%s' eliminado exitosamente", pcb->pid, args->param);
        } else {
            // Según enunciado: fallo en DELETE_CHECKPOINT solo informa, NO finaliza el Job
            if (op_st <= 0) {
                log_error(ctx->logger, "## (%d) - Error en DELETE_CHECKPOINT '%s': %s (el Job continúa su ejecución)",
                          pcb->pid, args->param, detalle_err);
            } else {
                log_warning(ctx->logger, "## (%d) - Error en DELETE_CHECKPOINT '%s': %s (el Job continúa su ejecución)",
                            pcb->pid, args->param, detalle_err);
            }
        }
        free(detalle_err);
    }

    // Enviar deslockeo a Placa si la syscall lockeó páginas
    if (args->operacion != SYSCALL_DELETE_CHECKPOINT) {
        pthread_mutex_lock(&ctx->m_placa_sync);
        t_buffer* buf_deslock = buffer_create();
        buffer_add_int(buf_deslock, pcb->pid);
        enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
        buffer_destroy(buf_deslock);
        pthread_mutex_unlock(&ctx->m_placa_sync);
        log_info(ctx->logger, "## (%d) - Deslockeo de páginas", pcb->pid);
    }

    pthread_mutex_lock(&ctx->m_blocked);
    list_remove_element(ctx->cola_blocked, pcb);
    pthread_mutex_unlock(&ctx->m_blocked);

    if (finalizar_job) {
        strncpy(pcb->motivo_fin, motivo_error, sizeof(pcb->motivo_fin) - 1);
        pcb->motivo_fin[sizeof(pcb->motivo_fin) - 1] = '\0';

        cambiar_estado_pcb(ctx, pcb, ESTADO_EXIT);

        pthread_mutex_lock(&ctx->m_exit);
        list_add(ctx->cola_exit, pcb);
        pthread_mutex_unlock(&ctx->m_exit);

        imprimir_estadisticas_job(ctx, pcb, pcb->motivo_fin);

        pthread_mutex_lock(&ctx->m_placa_sync);
        t_buffer* buf_placa = buffer_create();
        buffer_add_int(buf_placa, pcb->pid);
        enviar_paquete(ctx->socket_placa, FINALIZAR_JOB, buf_placa);
        buffer_destroy(buf_placa);
        pthread_mutex_unlock(&ctx->m_placa_sync);

        sem_post(&ctx->sem_multiprogramacion);
    } else {
        encolar_en_ready(ctx, pcb);
        log_info(ctx->logger, "## (%d) finalizó %s y pasa a READY", pcb->pid, nombre_servicio);
    }

    free(args->param);
    list_destroy_and_destroy_elements(args->fisicas, free);
    free(args);
    return NULL;
}

void* hilo_timer_quantum(void* arg) {
    t_argumentos_quantum* args = (t_argumentos_quantum*)arg;
    t_contexto_planificador* ctx = args->ctx;
    int core_id = args->core_id;
    int pid = args->pid;
    uint64_t dispatch_id = args->dispatch_id;
    free(args);

    usleep(ctx->quantum * 1000); // Wait quantum

    if (enviar_interrupcion_si_ejecutando(ctx, core_id, pid, FIN_QUANTUM,dispatch_id)) {
         log_info(ctx->logger, "Enviando FIN_QUANTUM a Core %d (PID %d, dispatch %llu)",
                  core_id, pid, (unsigned long long)dispatch_id);
        //log_info(ctx->logger, "Enviando FIN_QUANTUM a Core %d (PID %d)", core_id, pid);
    }
    return NULL;
}

