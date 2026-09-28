#include "planificador_server.h"
#include "planificador_syscalls.h"
#include "planificador_sched.h"
#include "planificador_sched_internals.h"
#include "planificador_proceso_inicial.h"
#include <commons/string.h>

void* atender_cliente(void* arg);
void* hilo_escuchar_placa(void* arg);

void iniciar_servidor_planificador(t_contexto_planificador* ctx) {
    pthread_t th_loader, th_labeler, th_logger;
    pthread_create(&th_loader, NULL, hilo_servicio_loader, ctx);
    pthread_detach(th_loader);
    pthread_create(&th_labeler, NULL, hilo_servicio_labeler, ctx);
    pthread_detach(th_labeler);
    pthread_create(&th_logger, NULL, hilo_servicio_logger, ctx);
    pthread_detach(th_logger);

    char* puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");
    ctx->socket_servidor = abrir_conexion(puerto_escucha);
    if (ctx->socket_servidor == -1) {
        log_error(ctx->logger, "Fallo al iniciar servidor de Planificador");
        exit(EXIT_FAILURE);
    }

    log_info(ctx->logger, "Servidor escuchando en %s", puerto_escucha);
    while (1) {
        int socket_cliente = aceptar_pedidos(ctx->socket_servidor);
        if (socket_cliente != -1) {
            t_hilo_cliente* hilo_info = malloc(sizeof(t_hilo_cliente));
            hilo_info->ctx = ctx;
            hilo_info->socket_cliente = socket_cliente;
            pthread_t hilo;
            pthread_create(&hilo, NULL, atender_cliente, hilo_info);
            pthread_detach(hilo);
        }
    }
}

void conectar_con_servidores(t_contexto_planificador* ctx) {
    char* ip_placa = config_get_string_value(ctx->config, "IP_PLACA");
    char* puerto_placa = config_get_string_value(ctx->config, "PUERTO_PLACA");
    char* ip_storage = config_get_string_value(ctx->config, "IP_STORAGE");
    char* puerto_storage = config_get_string_value(ctx->config, "PUERTO_STORAGE");

    ctx->socket_placa = conectar(ip_placa, puerto_placa);
    if (ctx->socket_placa != -1) {
        int resp = realizar_handshake(ctx->socket_placa, PLANIFICADOR, 0);
        atender_respuesta_handshake(resp, ctx->logger, "PLACA");
    }

    ctx->socket_storage = conectar(ip_storage, puerto_storage);
    if (ctx->socket_storage != -1) {
        int resp = realizar_handshake(ctx->socket_storage, PLANIFICADOR, 0);
        atender_respuesta_handshake(resp, ctx->logger, "STORAGE");
    }
}

void iniciar_comunicacion_con_placa(t_contexto_planificador* ctx, int pid, char* path_codigo) {
  t_buffer* buffer = buffer_create();
  buffer_add_int(buffer, pid);
  buffer_add_string(buffer, path_codigo);
  enviar_paquete(ctx->socket_placa, PATH_CODIGO, buffer);
}

void iniciar_comunicacion_con_core(t_contexto_planificador* ctx){
  t_pcb_core proceso_inicial;
  inicializar_contexto_ejecucion(&proceso_inicial.ctx_ejecucion);
  proceso_inicial.id_proceso = 0;
  comunicar_a_Core_proceso_inicial(proceso_inicial,ctx);
  // log_info(ctx->logger,"##(%d) Se crea el Job - Estado : %s",proceso_inicial.id_proceso,)
}

void* hilo_escuchar_placa(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;
    while(1) {
        int op_code = recibir_operacion(ctx->socket_placa);
        if (op_code == RESOLVER_PAGE_FAULT) {
            t_buffer* buffer = recibir_buffer(ctx->socket_placa);
            t_buffer_reader* reader = buffer_reader_create(buffer);
            int pid = buffer_read_int(reader);
            log_info(ctx->logger, "Placa resolvio PAGE_FAULT para PID %d, moviendo a READY", pid);
            
            t_pcb* pcb_desbloqueado = NULL;
            pthread_mutex_lock(&ctx->m_blocked);
            for (int i = 0; i < list_size(ctx->cola_blocked); i++) {
                t_pcb* pcb = list_get(ctx->cola_blocked, i);
                if (pcb->pid == pid) {
                    pcb_desbloqueado = list_remove(ctx->cola_blocked, i);
                    break;
                }
            }
            pthread_mutex_unlock(&ctx->m_blocked);
            
            if (pcb_desbloqueado != NULL) {
                encolar_en_ready(ctx, pcb_desbloqueado);
            }
            
            buffer_reader_destroy(reader);
            buffer_destroy(buffer);
        } else if (op_code <= 0) {
            log_error(ctx->logger, "Placa desconectada");
            break;
        }
    }
    return NULL;
}

void* atender_cliente(void* arg) {
    t_hilo_cliente* hilo_info = (t_hilo_cliente*)arg;
    t_contexto_planificador* ctx = hilo_info->ctx;
    int socket_cliente = hilo_info->socket_cliente;
    free(hilo_info);

    int modulo_id, core_id;
    if (recibir_handshake(socket_cliente, &modulo_id, &core_id)) {
        if (modulo_id == CORE) {
            enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
            log_info(ctx->logger, "## Módulo: CORE %d conectado", core_id);
            pthread_mutex_lock(&ctx->m_cores);
            ctx->socket_cores[core_id] = socket_cliente;
            ctx->core_libre[core_id] = true;
            ctx->core_pid[core_id] = -1;
            pthread_mutex_unlock(&ctx->m_cores);
            sem_post(&ctx->sem_cores_libres);
        } else {
            enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
            liberarSocket(socket_cliente);
            return NULL;
        }
    } else {
        liberarSocket(socket_cliente);
        return NULL;
    }

    while (1) {
        int op_code = recibir_operacion(socket_cliente);
        if (op_code <= 0) {
            log_info(ctx->logger, "Desconexión de CORE %d", core_id);
            pthread_mutex_lock(&ctx->m_cores);
            ctx->socket_cores[core_id] = -1;
            ctx->core_libre[core_id] = false;
            ctx->core_pid[core_id] = -1;
            pthread_mutex_unlock(&ctx->m_cores);
            liberarSocket(socket_cliente);
            break;
        }


        switch (op_code) {
            case FIN_QUANTUM: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                // Leemos los registros antes de destruir
                int pc_val = buffer_read_int(r);
                int p0_val = buffer_read_int(r);
                int p1_val = buffer_read_int(r);
                int p2_val = buffer_read_int(r);
                int p3_val = buffer_read_int(r);
                int p4_val = buffer_read_int(r);
                int p5_val = buffer_read_int(r);
                int ax_val = buffer_read_int(r);
                int bx_val = buffer_read_int(r);
                int cx_val = buffer_read_int(r);
                int dx_val = buffer_read_int(r);
                int e1_val = buffer_read_int(r);
                int e2_val = buffer_read_int(r);
                int e3_val = buffer_read_int(r);
                
                buffer_reader_destroy(r);
                buffer_destroy(buf);

                log_info(ctx->logger, "## Desalojo de PCB PID %d por Fin de Quantum en CORE %d", pid, core_id);

                // Remover de cola EXEC y pasarlo a READY
                pthread_mutex_lock(&ctx->m_exec);
                t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
                pthread_mutex_unlock(&ctx->m_exec);

                if (pcb != NULL) {
                    actualizar_estimacion_rafaga(ctx, pcb);

                    pcb->registros.PC = pc_val;
                    pcb->registros.P0 = p0_val;
                    pcb->registros.P1 = p1_val;
                    pcb->registros.P2 = p2_val;
                    pcb->registros.P3 = p3_val;
                    pcb->registros.P4 = p4_val;
                    pcb->registros.P5 = p5_val;
                    pcb->registros.AX = ax_val;
                    pcb->registros.BX = bx_val;
                    pcb->registros.CX = cx_val;
                    pcb->registros.DX = dx_val;
                    pcb->registros.E1 = e1_val;
                    pcb->registros.E2 = e2_val;
                    pcb->registros.E3 = e3_val;

                    pcb->estado = ESTADO_READY;
                    encolar_en_ready(ctx, pcb);
        
                    log_info(ctx->logger, "## Ingresa PCB PID %d a READY", pcb->pid);
                }


                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                ctx->core_pid[core_id] = -1;
                pthread_mutex_unlock(&ctx->m_cores);
                sem_post(&ctx->sem_cores_libres);

                
                break;
            }
            case FIN_PROCESO: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                int pc_val = buffer_read_int(r);
                int p0_val = buffer_read_int(r);
                int p1_val = buffer_read_int(r);
                int p2_val = buffer_read_int(r);
                int p3_val = buffer_read_int(r);
                int p4_val = buffer_read_int(r);
                int p5_val = buffer_read_int(r);
                int ax_val = buffer_read_int(r);
                int bx_val = buffer_read_int(r);
                int cx_val = buffer_read_int(r);
                int dx_val = buffer_read_int(r);
                int e1_val = buffer_read_int(r);
                int e2_val = buffer_read_int(r);
                int e3_val = buffer_read_int(r);
                
                buffer_reader_destroy(r);
                buffer_destroy(buf);

                log_info(ctx->logger, "## PCB PID %d finalizó su ejecución en CORE %d", pid, core_id);
                
                //  Quitar de EXEC y mover a EXIT
                    pthread_mutex_lock(&ctx->m_exec);
                    t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
                    pthread_mutex_unlock(&ctx->m_exec);        

                if (pcb != NULL) {
                    actualizar_estimacion_rafaga(ctx, pcb);

                    pcb->registros.PC = pc_val;
                    pcb->registros.P0 = p0_val;
                    pcb->registros.P1 = p1_val;
                    pcb->registros.P2 = p2_val;
                    pcb->registros.P3 = p3_val;
                    pcb->registros.P4 = p4_val;
                    pcb->registros.P5 = p5_val;
                    pcb->registros.AX = ax_val;
                    pcb->registros.BX = bx_val;
                    pcb->registros.CX = cx_val;
                    pcb->registros.DX = dx_val;
                    pcb->registros.E1 = e1_val;
                    pcb->registros.E2 = e2_val;
                    pcb->registros.E3 = e3_val;


                    pcb->estado = ESTADO_EXIT;
                    pthread_mutex_lock(&ctx->m_exit);
                    list_add(ctx->cola_exit, pcb);
                    pthread_mutex_unlock(&ctx->m_exit);
                    
                    imprimir_estadisticas_job(ctx, pcb);

                log_info(ctx->logger, "## Finaliza el proceso PID: %d (Pasa a EXIT)", pcb->pid);
                
                // Notificar a placa para liberar memoria
                t_buffer* buf_placa = buffer_create();
                buffer_add_int(buf_placa, pcb->pid);
                enviar_paquete(ctx->socket_placa, FINALIZAR_JOB, buf_placa);
                buffer_destroy(buf_placa);

                // Permitir que otro job pase de NEW a READY
                sem_post(&ctx->sem_multiprogramacion);
                    }

                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                ctx->core_pid[core_id] = -1;
                pthread_mutex_unlock(&ctx->m_cores);
                sem_post(&ctx->sem_cores_libres);
                break;
            }
            case PAGE_FAULT: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                int pagina_fault = buffer_read_int(r);
                
                // Leemos los registros (simil FIN_QUANTUM)
                int pc_val = buffer_read_int(r);
                int p0_val = buffer_read_int(r);
                int p1_val = buffer_read_int(r);
                int p2_val = buffer_read_int(r);
                int p3_val = buffer_read_int(r);
                int p4_val = buffer_read_int(r);
                int p5_val = buffer_read_int(r);
                int ax_val = buffer_read_int(r);
                int bx_val = buffer_read_int(r);
                int cx_val = buffer_read_int(r);
                int dx_val = buffer_read_int(r);
                int e1_val = buffer_read_int(r);
                int e2_val = buffer_read_int(r);
                int e3_val = buffer_read_int(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);
                
                log_info(ctx->logger, "## Page Fault PID: %d - Pagina: %d", pid, pagina_fault);
                
                pthread_mutex_lock(&ctx->m_exec);
                t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
                pthread_mutex_unlock(&ctx->m_exec);
                
                if (pcb != NULL) {
                    actualizar_estimacion_rafaga(ctx, pcb);
                    pcb->cantidadesDeDatos->cantPagFault++;
                    
                    pcb->registros.PC = pc_val;
                    pcb->registros.P0 = p0_val;
                    pcb->registros.P1 = p1_val;
                    pcb->registros.P2 = p2_val;
                    pcb->registros.P3 = p3_val;
                    pcb->registros.P4 = p4_val;
                    pcb->registros.P5 = p5_val;
                    pcb->registros.AX = ax_val;
                    pcb->registros.BX = bx_val;
                    pcb->registros.CX = cx_val;
                    pcb->registros.DX = dx_val;
                    pcb->registros.E1 = e1_val;
                    pcb->registros.E2 = e2_val;
                    pcb->registros.E3 = e3_val;
                    
                    pcb->estado = ESTADO_BLOCKED;
                    
                    pthread_mutex_lock(&ctx->m_blocked);
                    list_add(ctx->cola_blocked, pcb);
                    pthread_mutex_unlock(&ctx->m_blocked);
                    
                    // Enviar resolver a Placa
                    t_buffer* b_placa = buffer_create();
                    buffer_add_int(b_placa, pid);
                    buffer_add_int(b_placa, pagina_fault);
                    enviar_paquete(ctx->socket_placa, RESOLVER_PAGE_FAULT, b_placa);
                    buffer_destroy(b_placa);
                }
                
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                ctx->core_pid[core_id] = -1;
                pthread_mutex_unlock(&ctx->m_cores);
                sem_post(&ctx->sem_cores_libres);
                break;
            }
            case SYSCALL_LOAD_BATCH:
            case SYSCALL_LABEL:
            case SYSCALL_REPORT:
            case SYSCALL_SAVE_CHECKPOINT:
            case SYSCALL_LOAD_CHECKPOINT:
            case SYSCALL_DELETE_CHECKPOINT: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                
                incrementar_syscall(ctx, pid);
                
                int pc_val = buffer_read_int(r);
                int p0_val = buffer_read_int(r);
                int p1_val = buffer_read_int(r);
                int p2_val = buffer_read_int(r);
                int p3_val = buffer_read_int(r);
                int p4_val = buffer_read_int(r);
                int p5_val = buffer_read_int(r);
                int ax_val = buffer_read_int(r);
                int bx_val = buffer_read_int(r);
                int cx_val = buffer_read_int(r);
                int dx_val = buffer_read_int(r);
                int e1_val = buffer_read_int(r);
                int e2_val = buffer_read_int(r);
                int e3_val = buffer_read_int(r);
                
                char* param = buffer_read_string(r);
                int cant_fisicas = buffer_read_int(r);
                t_list* fisicas = list_create();
                for (int i=0; i<cant_fisicas; i++) {
                    t_traduccion_fisica* f = malloc(sizeof(t_traduccion_fisica));
                    f->dir_fisica = buffer_read_int(r);
                    f->tam_a_leer = buffer_read_int(r);
                    list_add(fisicas, f);
                }

                buffer_reader_destroy(r);
                buffer_destroy(buf);
                
                pthread_mutex_lock(&ctx->m_exec);
                t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
                pthread_mutex_unlock(&ctx->m_exec);
                
                if (pcb != NULL) {
                    actualizar_estimacion_rafaga(ctx, pcb);
                    
                    pcb->registros.PC = pc_val;
                    pcb->registros.P0 = p0_val;
                    pcb->registros.P1 = p1_val;
                    pcb->registros.P2 = p2_val;
                    pcb->registros.P3 = p3_val;
                    pcb->registros.P4 = p4_val;
                    pcb->registros.P5 = p5_val;
                    pcb->registros.AX = ax_val;
                    pcb->registros.BX = bx_val;
                    pcb->registros.CX = cx_val;
                    pcb->registros.DX = dx_val;
                    pcb->registros.E1 = e1_val;
                    pcb->registros.E2 = e2_val;
                    pcb->registros.E3 = e3_val;
                    
                    pcb->estado = ESTADO_BLOCKED;
                    
                    pthread_mutex_lock(&ctx->m_blocked);
                    list_add(ctx->cola_blocked, pcb);
                    pthread_mutex_unlock(&ctx->m_blocked);
                    
                    t_syscall_args* s_args = malloc(sizeof(t_syscall_args));
                    s_args->ctx = ctx;
                    s_args->pcb = pcb;
                    s_args->operacion = op_code;
                    s_args->param = string_duplicate(param);
                    s_args->fisicas = fisicas;
                    if (op_code == SYSCALL_LOAD_BATCH) {
                        pthread_mutex_lock(&ctx->m_loader);
                        list_add(ctx->cola_loader, s_args);
                        pthread_mutex_unlock(&ctx->m_loader);
                        sem_post(&ctx->sem_loader);
                    } else if (op_code == SYSCALL_LABEL) {
                        pthread_mutex_lock(&ctx->m_labeler);
                        list_add(ctx->cola_labeler, s_args);
                        pthread_mutex_unlock(&ctx->m_labeler);
                        sem_post(&ctx->sem_labeler);
                    } else if (op_code == SYSCALL_REPORT) {
                        pthread_mutex_lock(&ctx->m_logger);
                        list_add(ctx->cola_logger, s_args);
                        pthread_mutex_unlock(&ctx->m_logger);
                        sem_post(&ctx->sem_logger);
                    } else if (op_code == SYSCALL_SAVE_CHECKPOINT || op_code == SYSCALL_LOAD_CHECKPOINT || op_code == SYSCALL_DELETE_CHECKPOINT) {
                        pthread_t hilo_syscall;
                        pthread_create(&hilo_syscall, NULL, hilo_manejo_checkpoint, s_args);
                        pthread_detach(hilo_syscall);
                    }
                } else {
                    list_destroy_and_destroy_elements(fisicas, free);
                }
                
                free(param);
                
                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                ctx->core_pid[core_id] = -1;
                pthread_mutex_unlock(&ctx->m_cores);
                sem_post(&ctx->sem_cores_libres);
                break;
            }
            case SYSCALL_INIT_JOB: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                char* path = buffer_read_string(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);
                
                log_info(ctx->logger, "## Solicitud de INIT_JOB recibida. Archivo: %s", path);
                
                // Enviar OK al core
                enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);

                // Ingresar proceso al sistema
                ingresar_proceso_al_sistema(ctx, path);
                
                free(path);
                break;
            }
            case SYSCALL_ALLOC: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                int tamanio = buffer_read_int(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);
                
                incrementar_syscall(ctx, pid);
                incrementar_alloc(ctx, pid, tamanio);
                
                log_info(ctx->logger, "## Solicitud de ALLOC recibida. PID: %d, Tamaño: %d", pid, tamanio);
                
                // Sync con Placa
                pthread_mutex_lock(&ctx->m_placa_sync);
                t_buffer* buf_placa = buffer_create();
                buffer_add_int(buf_placa, pid);
                buffer_add_int(buf_placa, tamanio);
                enviar_paquete(ctx->socket_placa, ASIGNAR_ESPACIO, buf_placa);
                buffer_destroy(buf_placa);
                
                int op_placa = recibir_operacion(ctx->socket_placa);
                if (op_placa == HANDSHAKE_EXITOSO) { 
                    t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
                    t_buffer_reader* rp = buffer_reader_create(buf_resp_placa);
                    int dir_logica = buffer_read_int(rp);
                    buffer_reader_destroy(rp);
                    buffer_destroy(buf_resp_placa);
                    pthread_mutex_unlock(&ctx->m_placa_sync);
                    
                    enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
                    t_buffer* buf_resp_core = buffer_create();
                    buffer_add_int(buf_resp_core, dir_logica);
                    enviar_paquete(socket_cliente, ASIGNAR_ESPACIO, buf_resp_core); 
                    buffer_destroy(buf_resp_core);
                } else {
                    t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
                    buffer_destroy(buf_resp_placa); 
                    pthread_mutex_unlock(&ctx->m_placa_sync);
                    
                    enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
                }
                break;
            }
            case SYSCALL_FREE: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                int dir_logica = buffer_read_int(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);
                
                incrementar_syscall(ctx, pid);
                
                log_info(ctx->logger, "## Solicitud de FREE recibida. PID: %d, Dir Logica: %d", pid, dir_logica);
                
                // Sync con Placa
                pthread_mutex_lock(&ctx->m_placa_sync);
                t_buffer* buf_placa = buffer_create();
                buffer_add_int(buf_placa, pid);
                buffer_add_int(buf_placa, dir_logica);
                enviar_paquete(ctx->socket_placa, LIBERAR_ESPACIO, buf_placa);
                buffer_destroy(buf_placa);
                
                (void)recibir_operacion(ctx->socket_placa);
                t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
                buffer_destroy(buf_resp_placa);
                pthread_mutex_unlock(&ctx->m_placa_sync);
                
                enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
                t_buffer* buf_resp_core = buffer_create();
                enviar_paquete(socket_cliente, LIBERAR_ESPACIO, buf_resp_core);
                buffer_destroy(buf_resp_core);
                
                break;
            }
            default:
                break;
        }
    }
    return NULL;
}

