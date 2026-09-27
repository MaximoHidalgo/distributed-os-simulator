#include "planificador_utils.h"

static t_pcb* remover_de_cola_por_pid(t_list* cola, int pid);
static void* atender_cliente(void* arg);

typedef struct {
    t_contexto_planificador* ctx;
    int socket_cliente;
} t_hilo_cliente;

static void validar_y_cargar_configuracion(t_contexto_planificador* ctx, char* config_path) {
    ctx->config = config_create(config_path);
    if (ctx->config == NULL) {
        printf("Error: No se encontró archivo de configuración.\n");
        exit(EXIT_FAILURE);
    }

    char* level_log = config_has_property(ctx->config, "LOG_LEVEL") ? 
                      config_get_string_value(ctx->config, "LOG_LEVEL") : "INFO";
    ctx->logger = log_create("PLANIFICADOR.log", "PLANIFICADOR", 1, log_level_from_string(level_log));

    ctx->algoritmo_planificacion = config_get_string_value(ctx->config, "ALGORITMO_PLANIFICACION");
    ctx->quantum = config_get_int_value(ctx->config, "RR_QUANTUM");
}

void inicializar_entorno_planificador(t_contexto_planificador* ctx, char* config_path) {
    validar_y_cargar_configuracion(ctx, config_path);

    for (int i = 0; i < 10; i++) {
        ctx->socket_cores[i] = -1;
        ctx->core_libre[i] = true;
    }
    pthread_mutex_init(&ctx->m_cores, NULL);

    ctx->cola_new = list_create();
    ctx->cola_ready = list_create();
    ctx->cola_exec = list_create();
    ctx->cola_exit = list_create();

    pthread_mutex_init(&ctx->m_new, NULL);
    pthread_mutex_init(&ctx->m_ready, NULL);
    pthread_mutex_init(&ctx->m_exec, NULL);
    pthread_mutex_init(&ctx->m_exit, NULL);

   pthread_cond_init(&ctx->cond_hilos_ready, NULL);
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

// Función constructora del PCB (Privada/Auxiliar o Pública)
t_pcb* crear_pcb(t_contexto_planificador* ctx, int pid) {
    t_pcb* pcb = malloc(sizeof(t_pcb));
    if (pcb == NULL) {
        log_error(ctx->logger, "Error al asignar memoria para el PCB PID %d", pid);
        return NULL;
    }

    pcb->pid = pid;
    pcb->estado = ESTADO_NEW; 
    pcb->quantum = ctx->quantum;

    // Inicialización de registros en 0
    pcb->registros.PC = 0;
    pcb->registros.AX = 0;
    pcb->registros.BX = 0;
    pcb->registros.CX = 0;
    pcb->registros.DX = 0;
    pcb->registros.P0 = 0;
    pcb->registros.P1 = 0;
    pcb->registros.P2 = 0;
    pcb->registros.P3 = 0;
    pcb->registros.P4 = 0;
    pcb->registros.P5 = 0;
    pcb->registros.E1 = 0;
    pcb->registros.E2 = 0;
    pcb->registros.E3 = 0;

    return pcb;
}

// 
void ingresar_proceso_al_sistema(t_contexto_planificador* ctx, int pid) {
    t_pcb* pcb = crear_pcb(ctx, pid);
    if (pcb == NULL) return;

    // Paso por NEW (Largo Plazo)
    pthread_mutex_lock(&ctx->m_new);
    list_add(ctx->cola_new, pcb);
    pthread_mutex_unlock(&ctx->m_new);

    log_info(ctx->logger, "## Se crea el proceso PID: %d en NEW", pcb->pid);

    // Transición de NEW a READY
    pthread_mutex_lock(&ctx->m_new);
    list_remove_element(ctx->cola_new, pcb);
    pthread_mutex_unlock(&ctx->m_new);

    pcb->estado = ESTADO_READY;

    pthread_mutex_lock(&ctx->m_ready);
    list_add(ctx->cola_ready, pcb);
    
    // Despertamos al planificador de corto plazo
    pthread_cond_signal(&ctx->cond_hilos_ready);
    pthread_mutex_unlock(&ctx->m_ready);

    log_info(ctx->logger, "## Ingresa PCB PID %d a READY", pcb->pid);
}

// Algoritmo de Corto Plazo: FIFO / RR
static t_pcb* seleccionar_proximo_ejecutar(t_contexto_planificador* ctx) {
    pthread_mutex_lock(&ctx->m_ready);
    t_pcb* pcb = list_remove(ctx->cola_ready, 0); // Tanto FIFO como RR toman el primero
    pthread_mutex_unlock(&ctx->m_ready);
    return pcb;
}

static int obtener_core_libre(t_contexto_planificador* ctx) {
    pthread_mutex_lock(&ctx->m_cores);
    for (int i = 0; i < 10; i++) {
        if (ctx->socket_cores[i] != -1 && ctx->core_libre[i]) {
            ctx->core_libre[i] = false;
            pthread_mutex_unlock(&ctx->m_cores);
            return i;
        }
    }
    pthread_mutex_unlock(&ctx->m_cores);
    return -1;
}

// Hilo Planificador de Corto Plazo
static void* hilo_corto_plazo(void* arg) {
    t_contexto_planificador* ctx = (t_contexto_planificador*)arg;

    while (1) {
        pthread_mutex_lock(&ctx->m_ready);

        // Esperar mientras la cola de READY esté vacía
        while (list_is_empty(ctx->cola_ready)) {
            pthread_cond_wait(&ctx->cond_hilos_ready, &ctx->m_ready);
        }

        int core_id = obtener_core_libre(ctx);
        if (core_id == -1) {
            // Si no hay cores disponibles, liberamos la cola y esperamos un momento
            pthread_mutex_unlock(&ctx->m_ready);
            usleep(50000);
            continue;
        }

        // Extraemos el primer elemento de la cola
        t_pcb* pcb = list_remove(ctx->cola_ready, 0);
        pthread_mutex_unlock(&ctx->m_ready);

        pcb->estado = ESTADO_EXEC;

        pthread_mutex_lock(&ctx->m_exec);
        list_add(ctx->cola_exec, pcb);
        pthread_mutex_unlock(&ctx->m_exec);

        log_info(ctx->logger, "## Cambio de Contexto: Se ejecuta PCB PID: %d en CORE %d", pcb->pid, core_id);

        // Envío de paquete al Core
        t_buffer* buf = buffer_create();
        buffer_add_int(buf, pcb->pid);
        buffer_add_int(buf, pcb->quantum);

        // Enviar los registros inicializados / actualizados
        buffer_add_int(buf, pcb->registros.PC);
        buffer_add_int(buf, pcb->registros.P0);
        buffer_add_int(buf, pcb->registros.P1);
        buffer_add_int(buf, pcb->registros.P2);
        buffer_add_int(buf, pcb->registros.P3);
        buffer_add_int(buf, pcb->registros.P4);
        buffer_add_int(buf, pcb->registros.P5);
        buffer_add_int(buf, pcb->registros.AX);
        buffer_add_int(buf, pcb->registros.BX);
        buffer_add_int(buf, pcb->registros.CX);
        buffer_add_int(buf, pcb->registros.DX);
        buffer_add_int(buf, pcb->registros.E1);
        buffer_add_int(buf, pcb->registros.E2);
        buffer_add_int(buf, pcb->registros.E3);


        enviar_paquete(ctx->socket_cores[core_id], EJECUTAR_PCB, buf);
        buffer_destroy(buf);
    }
    return NULL;
}

void iniciar_hilos_planificadores(t_contexto_planificador* ctx) {
    pthread_t thread_cp;
    pthread_create(&thread_cp, NULL, hilo_corto_plazo, ctx);
    pthread_detach(thread_cp);
}

static void* atender_cliente(void* arg) {
    t_hilo_cliente* hilo_info = (t_hilo_cliente*)arg;
    t_contexto_planificador* ctx = hilo_info->ctx;
    int socket_cliente = hilo_info->socket_cliente;
    free(hilo_info);

    int modulo_id, core_id;
    if (recibir_handshake(socket_cliente, &modulo_id, &core_id)) {
        if (modulo_id == CORE) {
            enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
            log_info(ctx->logger, "## Módulo: CORE");
            pthread_mutex_lock(&ctx->m_cores);
            ctx->socket_cores[core_id] = socket_cliente;
            ctx->core_libre[core_id] = true;
            pthread_mutex_unlock(&ctx->m_cores);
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
            pthread_mutex_unlock(&ctx->m_cores);
            liberarSocket(socket_cliente);
            break;
        }

        switch (op_code) {
            case FIN_QUANTUM: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);

                log_info(ctx->logger, "## Desalojo de PCB PID %d por Fin de Quantum en CORE %d", pid, core_id);


                // Remover de cola EXEC y pasarlo a READY
                pthread_mutex_lock(&ctx->m_exec);
                t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
                pthread_mutex_unlock(&ctx->m_exec);

                if (pcb != NULL) {

                    
                    pcb->registros.PC = buffer_read_int(r);
                    pcb->registros.P0 = buffer_read_int(r);
                    pcb->registros.P1 = buffer_read_int(r);
                    pcb->registros.P2 = buffer_read_int(r);
                    pcb->registros.P3 = buffer_read_int(r);
                    pcb->registros.P4 = buffer_read_int(r);
                    pcb->registros.P5 = buffer_read_int(r);
                    pcb->registros.AX = buffer_read_int(r);
                    pcb->registros.BX = buffer_read_int(r);
                    pcb->registros.CX = buffer_read_int(r);
                    pcb->registros.DX = buffer_read_int(r);
                    pcb->registros.E1 = buffer_read_int(r);
                    pcb->registros.E2 = buffer_read_int(r);
                    pcb->registros.E3 = buffer_read_int(r);

                    pcb->estado = ESTADO_READY;
                    pthread_mutex_lock(&ctx->m_ready);
                    list_add(ctx->cola_ready, pcb);
                    pthread_cond_signal(&ctx->cond_hilos_ready);
                    pthread_mutex_unlock(&ctx->m_ready);
        
                    log_info(ctx->logger, "## Ingresa PCB PID %d a READY", pcb->pid);
                }


                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                pthread_mutex_unlock(&ctx->m_cores);

                
                break;
            }
            case FIN_PROCESO: {
                t_buffer* buf = recibir_buffer(socket_cliente);
                t_buffer_reader* r = buffer_reader_create(buf);
                int pid = buffer_read_int(r);
                buffer_reader_destroy(r);
                buffer_destroy(buf);

                log_info(ctx->logger, "## PCB PID %d finalizó su ejecución en CORE %d", pid, core_id);
                
                //  Quitar de EXEC y mover a EXIT
                    pthread_mutex_lock(&ctx->m_exec);
                    t_pcb* pcb = remover_de_cola_por_pid(ctx->cola_exec, pid);
                    pthread_mutex_unlock(&ctx->m_exec);        

                if (pcb != NULL) {


                    pcb->registros.PC = buffer_read_int(r);
                    pcb->registros.P0 = buffer_read_int(r);
                    pcb->registros.P1 = buffer_read_int(r);
                    pcb->registros.P2 = buffer_read_int(r);
                    pcb->registros.P3 = buffer_read_int(r);
                    pcb->registros.P4 = buffer_read_int(r);
                    pcb->registros.P5 = buffer_read_int(r);
                    pcb->registros.AX = buffer_read_int(r);
                    pcb->registros.BX = buffer_read_int(r);
                    pcb->registros.CX = buffer_read_int(r);
                    pcb->registros.DX = buffer_read_int(r);
                    pcb->registros.E1 = buffer_read_int(r);
                    pcb->registros.E2 = buffer_read_int(r);
                    pcb->registros.E3 = buffer_read_int(r);


                    pcb->estado = ESTADO_EXIT;
                    pthread_mutex_lock(&ctx->m_exit);
                    list_add(ctx->cola_exit, pcb);
                    pthread_mutex_unlock(&ctx->m_exit);

                log_info(ctx->logger, "## Finaliza el proceso PID: %d (Pasa a EXIT)", pcb->pid);
                    }

                // Liberar Core
                pthread_mutex_lock(&ctx->m_cores);
                ctx->core_libre[core_id] = true;
                pthread_mutex_unlock(&ctx->m_cores);
                break;
            }
            default:
                break;
        }
    }
    return NULL;
}

void iniciar_servidor_planificador(t_contexto_planificador* ctx) {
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


static t_pcb* remover_de_cola_por_pid(t_list* cola, int pid) {
    for (int i = 0; i < list_size(cola); i++) {
        t_pcb* pcb = list_get(cola, i);
        if (pcb->pid == pid) {
            return list_remove(cola, i);
        }
    }
    return NULL;
}