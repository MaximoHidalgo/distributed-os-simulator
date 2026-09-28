#include "placa_utils.h"
#include "placa_offload.h"
#include "placa_paginacion.h"

typedef struct {
    t_contexto_placa* ctx;
    int socket_cliente;
} t_hilo_cliente;

static void validar_y_cargar_configuracion(t_contexto_placa* ctx, char* config_path) {
    ctx->config = config_create(config_path);
    if (ctx->config == NULL) {
        printf("Error: No se encontro el archivo de configuracion.\n");
        exit(EXIT_FAILURE);
    }
    
    char* level_log = "INFO";
    if (config_has_property(ctx->config, "LOG_LEVEL")) {
        level_log = config_get_string_value(ctx->config, "LOG_LEVEL");
    }
    ctx->logger = log_create("PLACA.log", "PLACA", 1, log_level_from_string(level_log));

    if (!config_has_property(ctx->config, "PUERTO_ESCUCHA") ||
        !config_has_property(ctx->config, "TAM_MEMORIA") ||
        !config_has_property(ctx->config, "TAM_PAGINA") ||
        !config_has_property(ctx->config, "ALGORITMO_REEMPLAZO") ||
        !config_has_property(ctx->config, "PATH_INSTRUCCIONES") ||
        !config_has_property(ctx->config, "PATH_OFFLOAD") ||
        !config_has_property(ctx->config, "TAM_OFFLOAD")) {
        
        log_error(ctx->logger, "Error: Faltan claves criticas en el archivo de configuracion (PUERTO_ESCUCHA, TAM_MEMORIA, TAM_PAGINA, ALGORITMO, etc).");
        log_destroy(ctx->logger);
        config_destroy(ctx->config);
        exit(EXIT_FAILURE);
    }

    ctx->tam_memoria = config_get_int_value(ctx->config, "TAM_MEMORIA");
    ctx->tam_pagina = config_get_int_value(ctx->config, "TAM_PAGINA");
    ctx->algoritmo_reemplazo = config_get_string_value(ctx->config, "ALGORITMO_REEMPLAZO");
    ctx->path_instrucciones = config_get_string_value(ctx->config, "PATH_INSTRUCCIONES");
    ctx->path_offload = config_get_string_value(ctx->config, "PATH_OFFLOAD");
    ctx->tam_offload = config_get_int_value(ctx->config, "TAM_OFFLOAD");

    if (config_has_property(ctx->config, "RETARDO_MEMORIA")) {
        ctx->retardo_memoria = config_get_int_value(ctx->config, "RETARDO_MEMORIA");
    } else {
        ctx->retardo_memoria = 0;
        log_warning(ctx->logger, "Falta RETARDO_MEMORIA, asumiendo 0");
    }

    if (config_has_property(ctx->config, "RETARDO_OFFLOAD")) {
        ctx->retardo_offload = config_get_int_value(ctx->config, "RETARDO_OFFLOAD");
    } else {
        ctx->retardo_offload = 0;
        log_warning(ctx->logger, "Falta RETARDO_OFFLOAD, asumiendo 0");
    }
}

void inicializar_entorno_placa(t_contexto_placa* ctx, char* config_path) {
    for (int i = 0; i < 10; i++) ctx->socket_cores[i] = -1;
    validar_y_cargar_configuracion(ctx, config_path);
    ctx->instrucciones_por_pid = dictionary_create();
    inicializar_archivo_offload(ctx);
    inicializar_paginacion(ctx);
}

static void procesar_mensaje_planificador(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    
    char* mensaje = buffer_read_string(reader);
    log_info(ctx->logger, "PLANIFICADOR DICE: %s", mensaje);
    free(mensaje);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);

    // Ciclo 5: Enviar FIN DE CICLO a Core conectado
    for (int i = 0; i < 10; i++) {
        if (ctx->socket_cores[i] != -1) {
            t_buffer* buf_core = buffer_create();
            buffer_add_string(buf_core, "FIN DE CICLO");
            enviar_paquete(ctx->socket_cores[i], MENSAJE, buf_core);
            log_info(ctx->logger, "Mensaje enviado a CORE %d", i);
        }
    }
}

static void procesar_mensaje_core(t_contexto_placa* ctx, int socket_cliente, int core_id) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    
    char* mensaje = buffer_read_string(reader);
    log_info(ctx->logger, "CORE %d DICE: %s", core_id, mensaje);
    free(mensaje);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

static void* atender_cliente(void* arg) {
    t_hilo_cliente* hilo_info = (t_hilo_cliente*)arg;
    t_contexto_placa* ctx = hilo_info->ctx;
    int socket_cliente = hilo_info->socket_cliente;
    free(hilo_info);

    int modulo_id, core_id;
    if (recibir_handshake(socket_cliente, &modulo_id, &core_id)) {
        if (modulo_id == PLANIFICADOR) {
            enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
            log_info(ctx->logger, "## Módulo: PLANIFICADOR");
        } else if (modulo_id == CORE) {
            enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
            log_info(ctx->logger, "## Módulo: CORE (ID: %d)", core_id);
            ctx->socket_cores[core_id] = socket_cliente;
        } else {
            enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
            log_error(ctx->logger, "## Handshake rechazado: modulo desconocido (%d)", modulo_id);
            liberarSocket(socket_cliente);
            return NULL;
        }
    } else {
        log_error(ctx->logger, "## Error al recibir handshake");
        liberarSocket(socket_cliente);
        return NULL;
    }

    while (1) {
        int op_code = recibir_operacion(socket_cliente);
        if (op_code <= 0) {
            log_info(ctx->logger, "## Cliente desconectado");
            if (modulo_id == CORE) ctx->socket_cores[core_id] = -1;
            liberarSocket(socket_cliente);
            break;
        }

        switch (op_code) {
            case MENSAJE:
                if (modulo_id == PLANIFICADOR) procesar_mensaje_planificador(ctx, socket_cliente);
                else if (modulo_id == CORE) procesar_mensaje_core(ctx, socket_cliente, core_id);
                break;
            case CREAR_JOB:
                if (modulo_id == PLANIFICADOR) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int pid = buffer_read_int(reader);
                    char* path = buffer_read_string(reader);
                    
                    // Parsear archivo de pseudocodigo
                    FILE* f = fopen(path, "r");
                    if (f != NULL) {
                        t_list* instrucciones = list_create();
                        char linea[256];
                        while(fgets(linea, sizeof(linea), f) != NULL) {
                            if(linea[strlen(linea)-1] == '\n') linea[strlen(linea)-1] = '\0';
                            list_add(instrucciones, string_duplicate(linea));
                        }
                        fclose(f);
                        char key_pid[10];
                        sprintf(key_pid, "%d", pid);
                        dictionary_put(ctx->instrucciones_por_pid, key_pid, instrucciones);
                        log_info(ctx->logger, "Instrucciones cargadas para PID %d desde %s", pid, path);
                        
                        crear_job_en_memoria(ctx, pid);
                    } else {
                        log_error(ctx->logger, "No se pudo abrir el archivo %s para PID %d", path, pid);
                    }
                    
                    free(path);
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            case PEDIR_TAM_PAGINA:
                if (modulo_id == CORE) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer* resp_buf = buffer_create();
                    buffer_add_int(resp_buf, ctx->tam_pagina);
                    enviar_paquete(socket_cliente, PEDIR_TAM_PAGINA, resp_buf);
                    buffer_destroy(buffer);
                }
                break;
            case LEER_INSTRUCCION:
                if (modulo_id == CORE) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int jid = buffer_read_int(reader);
                    int pc = buffer_read_int(reader);
                    
                    char key_pid[10];
                    sprintf(key_pid, "%d", jid);
                    t_list* instrucciones = dictionary_get(ctx->instrucciones_por_pid, key_pid);
                    
                    char* instr_text = "EXIT";
                    if (instrucciones != NULL && pc >= 0 && pc < list_size(instrucciones)) {
                        instr_text = list_get(instrucciones, pc);
                        log_info(ctx->logger, "CORE %d pidio instruccion PID: %d, PC: %d -> '%s'", core_id, jid, pc, instr_text);
                    } else {
                        log_warning(ctx->logger, "Instruccion no encontrada o PC fuera de limite para PID %d PC %d", jid, pc);
                    }
                    
                    // Enviar instruccion
                    t_buffer* resp_buf = buffer_create();
                    buffer_add_string(resp_buf, instr_text);
                    enviar_paquete(socket_cliente, LEER_INSTRUCCION, resp_buf);
                    
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            case PEDIR_MARCO:
                if (modulo_id == CORE) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int jid = buffer_read_int(reader);
                    int nro_pagina = buffer_read_int(reader);
                    
                    log_info(ctx->logger, "CORE %d pide marco para PID %d Pagina %d", core_id, jid, nro_pagina);
                    usleep(ctx->retardo_memoria * 1000); // Retardo de acceso a tabla de paginas
                    
                    int marco = obtener_marco_de_pagina(ctx, jid, nro_pagina);
                    t_buffer* resp_buf = buffer_create();
                    
                    buffer_add_int(resp_buf, marco); 
                    enviar_paquete(socket_cliente, PEDIR_MARCO, resp_buf);
                    
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            case RESOLVER_PAGE_FAULT:
                if (modulo_id == PLANIFICADOR) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int pid = buffer_read_int(reader);
                    int page = buffer_read_int(reader);
                    
                    log_info(ctx->logger, "PAGE FAULT peticion del Planificador para PID %d Pagina %d", pid, page);
                    
                    // Resolucion Real (Traer de Swap/Offload, Algoritmo LRU/Clock-M)
                    resolver_page_fault(ctx, pid, page);
                    
                    log_info(ctx->logger, "PAGE FAULT resuelto para PID %d", pid);
                    
                    t_buffer* resp_buf = buffer_create();
                    buffer_add_int(resp_buf, pid);
                    enviar_paquete(socket_cliente, RESOLVER_PAGE_FAULT, resp_buf);
                    
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            case LEER_MEMORIA:
                if (modulo_id == CORE || modulo_id == PLANIFICADOR) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int jid = buffer_read_int(reader);
                    int cant_dfs = buffer_read_int(reader);
                    
                    log_info(ctx->logger, "CORE %d solicita LEER_MEMORIA (PID %d, %d accesos físicos)", core_id, jid, cant_dfs);
                    usleep(ctx->retardo_memoria * 1000);
                    
                    void* stream = malloc(1024); // max for simple instructions
                    int total_leido = 0;
                    
                    for(int i = 0; i < cant_dfs; i++) {
                        int df = buffer_read_int(reader);
                        int tam = buffer_read_int(reader);
                        
                        int marco = df / ctx->tam_pagina;
                        t_pagina* pag = (t_pagina*)ctx->paginas_en_ram[marco];
                        if (pag != NULL) pag->uso = true;
                        
                        memcpy(stream + total_leido, ctx->memoria_principal + df, tam);
                        total_leido += tam;
                    }
                    
                    t_buffer* resp_buf = buffer_create();
                    buffer_add_int(resp_buf, total_leido);
                    buffer_add_stream(resp_buf, stream, total_leido);
                    enviar_paquete(socket_cliente, LEER_MEMORIA, resp_buf);
                    
                    free(stream);
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            case ESCRIBIR_MEMORIA:
                if (modulo_id == CORE || modulo_id == PLANIFICADOR) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int jid = buffer_read_int(reader);
                    int cant_dfs = buffer_read_int(reader);
                    
                    log_info(ctx->logger, "CORE %d solicita ESCRIBIR_MEMORIA (PID %d, %d accesos físicos)", core_id, jid, cant_dfs);
                    usleep(ctx->retardo_memoria * 1000);
                    
                    for(int i = 0; i < cant_dfs; i++) {
                        int df = buffer_read_int(reader);
                        int tam = buffer_read_int(reader);
                        void* datos = buffer_read_stream(reader, tam);
                        
                        int marco = df / ctx->tam_pagina;
                        t_pagina* pag = (t_pagina*)ctx->paginas_en_ram[marco];
                        if (pag != NULL) {
                            pag->uso = true;
                            pag->modificado = true;
                        }
                        
                        memcpy(ctx->memoria_principal + df, datos, tam);
                        free(datos);
                    }
                    
                    t_buffer* resp_buf = buffer_create();
                    buffer_add_int(resp_buf, 1); // ok
                    enviar_paquete(socket_cliente, ESCRIBIR_MEMORIA, resp_buf);
                    
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            case ASIGNAR_ESPACIO:
                if (modulo_id == PLANIFICADOR) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int pid = buffer_read_int(reader);
                    int tamanio = buffer_read_int(reader);
                    
                    int res = asignar_espacio(ctx, pid, tamanio);
                    if (res != -1) {
                        enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
                        t_buffer* resp_buf = buffer_create();
                        buffer_add_int(resp_buf, res); // dir logica
                        enviar_paquete(socket_cliente, ASIGNAR_ESPACIO, resp_buf);
                        buffer_destroy(resp_buf);
                    } else {
                        enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
                    }
                    
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            case LIBERAR_ESPACIO:
                if (modulo_id == PLANIFICADOR) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int pid = buffer_read_int(reader);
                    int dir_logica = buffer_read_int(reader);
                    
                    liberar_espacio(ctx, pid, dir_logica);
                    
                    enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
                    
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            case FINALIZAR_JOB:
                if (modulo_id == PLANIFICADOR) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int pid = buffer_read_int(reader);
                    
                    finalizar_job_en_memoria(ctx, pid);
                    
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            case DESLOCKEO_PAGINAS:
                if (modulo_id == PLANIFICADOR || modulo_id == CORE) {
                    t_buffer* buffer = recibir_buffer(socket_cliente);
                    t_buffer_reader* reader = buffer_reader_create(buffer);
                    int pid = buffer_read_int(reader);
                    
                    deslockear_paginas(ctx, pid);
                    
                    buffer_reader_destroy(reader);
                    buffer_destroy(buffer);
                }
                break;
            default:
                log_warning(ctx->logger, "Operacion desconocida recibida");
                break;
        }
    }
    return NULL;
}

void iniciar_servidor_placa(t_contexto_placa* ctx) {
    char* puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");
    ctx->socket_servidor = abrir_conexion(puerto_escucha);
    if (ctx->socket_servidor == -1) {
        log_error(ctx->logger, "Fallo al iniciar servidor de Placa");
        exit(EXIT_FAILURE);
    }
    
    log_info(ctx->logger, "Servidor Placa escuchando en el puerto %s", puerto_escucha);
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
