#include "planificador_syscalls.h"
#include "planificador_sched.h"
#include "planificador_core.h"
void* hilo_servicio_loader(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;
    char* path_datos = config_get_string_value(ctx->config, "PATH_DATOS");
    int retardo_loader = config_get_int_value(ctx->config, "RETARDO_LOADER");

    while (1) {
        sem_wait(&ctx->sem_loader);
        
        pthread_mutex_lock(&ctx->m_loader);
        t_syscall_args* args = list_remove(ctx->cola_loader, 0);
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
                
                void* buffer = malloc(size_total);
                memset(buffer, 0, size_total);
                fread(buffer, 1, size_total, f);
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
                    buffer_add_stream(buf, buffer + offset, tf->tam_a_leer);
                    offset += tf->tam_a_leer;
                }
                
                enviar_paquete(ctx->socket_placa, ESCRIBIR_MEMORIA, buf);
                buffer_destroy(buf);
                
                (void)recibir_operacion(ctx->socket_placa);
                t_buffer* resp = recibir_buffer(ctx->socket_placa);
                buffer_destroy(resp);
                pthread_mutex_unlock(&ctx->m_placa_sync);
                //aca podria ir un for para loggear las operaciones de escritura de placa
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

    while (1) {
        sem_wait(&ctx->sem_labeler);
        
        pthread_mutex_lock(&ctx->m_labeler);
        t_syscall_args* args = list_remove(ctx->cola_labeler, 0);
        pthread_mutex_unlock(&ctx->m_labeler);
        
        if (args) {
            log_info(ctx->logger, "## (%d) inicia LABEL", args->pcb->pid);
            
            int size_total = 0;
            for (int i=0; i<list_size(args->fisicas); i++) {
                t_traduccion_fisica* tf = list_get(args->fisicas, i);
                size_total += tf->tam_a_leer;
            }
            log_info(ctx->logger, "## (%d) - Ingrese %d caracteres:", args->pcb->pid, size_total);
            //printf("\n## JID: %d - Ingrese %d caracteres: ", args->pcb->pid, size_total);
            char* input = malloc(size_total + 256);
            if (fgets(input, size_total + 256, stdin)) {
                input[strcspn(input, "\n")] = 0;
            }
            
            // Pad or truncate
            void* buffer = malloc(size_total);
            memset(buffer, 0, size_total);
            int copy_len = strlen(input);
            if (copy_len > size_total) copy_len = size_total;
            memcpy(buffer, input, copy_len);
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
                buffer_add_stream(buf, buffer + offset, tf->tam_a_leer);
                offset += tf->tam_a_leer;
            }
            
            enviar_paquete(ctx->socket_placa, ESCRIBIR_MEMORIA, buf);
            buffer_destroy(buf);
            
            (void)recibir_operacion(ctx->socket_placa);
            t_buffer* resp = recibir_buffer(ctx->socket_placa);
            buffer_destroy(resp);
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
            log_info(ctx->logger, "## %d finalizó LABEL y pasa a READY", args->pcb->pid);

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

    while (1) {
        sem_wait(&ctx->sem_logger);
        
        pthread_mutex_lock(&ctx->m_logger);
        t_syscall_args* args = list_remove(ctx->cola_logger, 0);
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
            }
            
            enviar_paquete(ctx->socket_placa, LEER_MEMORIA, buf);
            buffer_destroy(buf);
            
            (void)recibir_operacion(ctx->socket_placa);
            t_buffer* resp = recibir_buffer(ctx->socket_placa);
            t_buffer_reader* r = buffer_reader_create(resp);
            int total_leido = buffer_read_int(r);
            void* datos = buffer_read_stream(r, total_leido);
            buffer_reader_destroy(r);
            buffer_destroy(resp);
            pthread_mutex_unlock(&ctx->m_placa_sync);
            
            FILE* f = fopen(path_reportes, "a");
            if (f) {
                //fprintf(f, "## JID: %d - ", args->pcb->pid);
                fprintf(f, "## (%d) - ", args->pcb->pid);
                unsigned char* ptr = (unsigned char*)datos;
                for (int i=0; i<total_leido; i++) {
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

void* hilo_manejo_checkpoint(void* arg) {
    t_syscall_args* args = (t_syscall_args*)arg;
    t_contexto_planificador* ctx = args->ctx;
    t_pcb* pcb = args->pcb;

    if (args->operacion == SYSCALL_SAVE_CHECKPOINT) {
        log_info(ctx->logger, "## JID: %d - Ejecutando SAVE_CHECKPOINT (%s)", pcb->pid, args->param);
        usleep(500000);
        log_info(ctx->logger, "Storage Desactivado - Operacion SAVE_CHECKPOINT mockeada");
    } else if (args->operacion == SYSCALL_LOAD_CHECKPOINT) {
        log_info(ctx->logger, "## JID: %d - Ejecutando LOAD_CHECKPOINT (%s)", pcb->pid, args->param);
        usleep(500000);
        log_info(ctx->logger, "Storage Desactivado - Operacion LOAD_CHECKPOINT mockeada");
    } else if (args->operacion == SYSCALL_DELETE_CHECKPOINT) {
        log_info(ctx->logger, "## JID: %d - Ejecutando DELETE_CHECKPOINT (%s)", pcb->pid, args->param);
        usleep(500000);
        log_info(ctx->logger, "Storage Desactivado - Operacion DELETE_CHECKPOINT mockeada");
    }

    // Enviar deslockeo a Placa
    pthread_mutex_lock(&ctx->m_placa_sync);
    t_buffer* buf_deslock = buffer_create();
    buffer_add_int(buf_deslock, pcb->pid);
    enviar_paquete(ctx->socket_placa, DESLOCKEO_PAGINAS, buf_deslock);
    buffer_destroy(buf_deslock);
    pthread_mutex_unlock(&ctx->m_placa_sync);
    log_info(ctx->logger, "## (%d) - Deslockeo de páginas", pcb->pid);

    pthread_mutex_lock(&ctx->m_blocked);
    list_remove_element(ctx->cola_blocked, pcb);
    pthread_mutex_unlock(&ctx->m_blocked);

    encolar_en_ready(ctx, pcb);
    log_info(ctx->logger, "## Ingresa PCB PID %d a READY (Post Checkpoint)", pcb->pid);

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

