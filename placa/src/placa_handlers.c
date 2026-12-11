#include "placa_handlers.h"
#include "placa_offload.h"
#include "placa_paginacion.h"
#include <string.h>

void procesar_mensaje_planificador(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    
    char* mensaje = buffer_read_string(reader);
    log_info(ctx->logger, "PLANIFICADOR DICE: %s", mensaje);
    free(mensaje);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);

    for (int i = 0; i < 10; i++) {
        if (ctx->socket_cores[i] != -1) {
            t_buffer* buf_core = buffer_create();
            buffer_add_string(buf_core, "FIN DE CICLO");
            enviar_paquete(ctx->socket_cores[i], MENSAJE, buf_core);
            log_info(ctx->logger, "Mensaje enviado a CORE %d", i);
            buffer_destroy(buf_core);
        }
    }
}

void procesar_mensaje_core(t_contexto_placa* ctx, int socket_cliente, int core_id) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    
    char* mensaje = buffer_read_string(reader);
    log_info(ctx->logger, "CORE %d DICE: %s", core_id, mensaje);
    free(mensaje);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void procesar_crear_job(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int pid = buffer_read_int(reader);
    char* path = buffer_read_string(reader);
    
    char full_path[512] = "";
    FILE* f = fopen(path, "r");
    const char* path_abierto = path;
    if (f == NULL && ctx->path_instrucciones != NULL) {
        size_t len_base = strlen(ctx->path_instrucciones);
        bool tiene_barra = len_base > 0 && ctx->path_instrucciones[len_base - 1] == '/';
        snprintf(full_path, sizeof(full_path), "%s%s%s", ctx->path_instrucciones, tiene_barra ? "" : "/", path);
        f = fopen(full_path, "r");
        if (f != NULL) {
            path_abierto = full_path;
        }
    }
    if (f != NULL) {
        t_list* instrucciones = list_create();
        char linea[256];
        while (fgets(linea, sizeof(linea), f) != NULL) {
            size_t len = strlen(linea);
            while (len > 0 && (linea[len - 1] == '\n' || linea[len - 1] == '\r')) {
                linea[--len] = '\0';
            }
            if (len == 0) continue;
            list_add(instrucciones, string_duplicate(linea));
        }
        fclose(f);
        char key_pid[10];
        sprintf(key_pid, "%d", pid);
        pthread_mutex_lock(&ctx->m_paginacion);
        dictionary_put(ctx->instrucciones_por_pid, key_pid, instrucciones);
        pthread_mutex_unlock(&ctx->m_paginacion);
        log_info(ctx->logger, "Instrucciones cargadas para PID %d desde %s", pid, path_abierto);
        
        crear_job_en_memoria(ctx, pid);
    } else {
        log_error(ctx->logger, "No se pudo abrir el archivo '%s' (ni '%s') para PID %d", path, full_path, pid);
    }
    
    free(path);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);

    enviar_codigo(socket_cliente, CREAR_JOB);
}

void procesar_pedir_tam_pagina(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer* resp_buf = buffer_create();
    buffer_add_int(resp_buf, ctx->tam_pagina);
    enviar_paquete(socket_cliente, PEDIR_TAM_PAGINA, resp_buf);
    buffer_destroy(resp_buf);
    buffer_destroy(buffer);
}

void procesar_leer_instruccion(t_contexto_placa* ctx, int socket_cliente, int core_id) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int jid = buffer_read_int(reader);
    int pc = buffer_read_int(reader);
    
    char key_pid[10];
    sprintf(key_pid, "%d", jid);
    pthread_mutex_lock(&ctx->m_paginacion);
    t_list* instrucciones = dictionary_get(ctx->instrucciones_por_pid, key_pid);
    
    char* instr_copia = NULL;
    if (instrucciones != NULL && pc >= 0 && pc < list_size(instrucciones)) {
        char* instr_text = list_get(instrucciones, pc);
        instr_copia = string_duplicate(instr_text);
        log_info(ctx->logger, "## JID: %d - Obtener instrucción: %d - Instrucción: %s", jid, pc, instr_copia);
    } else {
        instr_copia = string_duplicate("EXIT");
        log_warning(ctx->logger, "Instruccion no encontrada o PC fuera de limite para PID %d PC %d", jid, pc);
    }
    pthread_mutex_unlock(&ctx->m_paginacion);

    if (ctx->retardo_memoria > 0) {
        usleep(ctx->retardo_memoria * 1000);
    }

    t_buffer* resp_buf = buffer_create();
    buffer_add_string(resp_buf, instr_copia);
    enviar_paquete(socket_cliente, LEER_INSTRUCCION, resp_buf);
    buffer_destroy(resp_buf);
    free(instr_copia);
    
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void procesar_pedir_marco(t_contexto_placa* ctx, int socket_cliente, int core_id) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int jid = buffer_read_int(reader);
    int nro_pagina = buffer_read_int(reader);
    
    log_info(ctx->logger, "CORE %d pide marco para PID %d Pagina %d", core_id, jid, nro_pagina);
    usleep(ctx->retardo_memoria * 1000); 
    
    int marco = obtener_marco_de_pagina(ctx, jid, nro_pagina);
    t_buffer* resp_buf = buffer_create();
    
    buffer_add_int(resp_buf, marco); 
    enviar_paquete(socket_cliente, PEDIR_MARCO, resp_buf);
    buffer_destroy(resp_buf);
    
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void procesar_resolver_page_fault(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int pid = buffer_read_int(reader);
    int page = buffer_read_int(reader);

    log_info(ctx->logger, "PAGE FAULT peticion del Planificador para PID %d Pagina %d", pid, page);

    resolver_page_fault(ctx, pid, page);

    log_info(ctx->logger, "PAGE FAULT resuelto para PID %d", pid);

    t_buffer* resp_buf = buffer_create();
    buffer_add_int(resp_buf, pid);
    enviar_paquete(socket_cliente, RESOLVER_PAGE_FAULT, resp_buf);
    buffer_destroy(resp_buf);

    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void procesar_leer_memoria(t_contexto_placa* ctx, int socket_cliente, int core_id) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int jid = buffer_read_int(reader);
    int cant_dfs = buffer_read_int(reader);

    log_debug(ctx->logger, "CORE %d solicita LEER_MEMORIA (PID %d, %d accesos físicos)", core_id, jid, cant_dfs);
    usleep(ctx->retardo_memoria * 1000);

    void* stream = NULL;
    int total_leido = 0;
    int frames_totales = ctx->tam_memoria / ctx->tam_pagina;

    pthread_mutex_lock(&ctx->m_paginacion);
    pthread_mutex_lock(&ctx->m_memoria_ram);
    for(int i = 0; i < cant_dfs; i++) {
        int df = buffer_read_int(reader);
        int tam = buffer_read_int(reader);
        if (df < 0 || tam < 0 || df + tam > ctx->tam_memoria) {
            log_error(ctx->logger, "Acceso fuera de rango en LEER_MEMORIA (PID %d, df %d, tam %d)", jid, df, tam);
            continue;
        }
        if (tam == 0) continue;

        int marco = df / ctx->tam_pagina;
        if (marco >= 0 && marco < frames_totales) {
            t_pagina* pag = (t_pagina*)ctx->paginas_en_ram[marco];
            if (pag != NULL) {
                pag->uso = true;
                pag->tiempo_carga = obtener_tiempo_actual();
            }
        }

        void* nuevo_stream = realloc(stream, total_leido + tam);
        if (nuevo_stream == NULL) {
            log_error(ctx->logger, "Error al reservar memoria en LEER_MEMORIA (PID %d)", jid);
            break;
        }
        stream = nuevo_stream;
        memcpy((char*)stream + total_leido, (char*)ctx->memoria_principal + df, tam);
        log_info(ctx->logger, "## JID: %d - Lectura - Dir. Física: %d - Tamaño: %d", jid, df, tam);
        total_leido += tam;
    }
    pthread_mutex_unlock(&ctx->m_memoria_ram);
    pthread_mutex_unlock(&ctx->m_paginacion);

    t_buffer* resp_buf = buffer_create();
    buffer_add_int(resp_buf, total_leido);
    buffer_add_stream(resp_buf, stream, total_leido);
    enviar_paquete(socket_cliente, LEER_MEMORIA, resp_buf);
    buffer_destroy(resp_buf);

    free(stream);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void procesar_escribir_memoria(t_contexto_placa* ctx, int socket_cliente, int core_id) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int jid = buffer_read_int(reader);
    int cant_dfs = buffer_read_int(reader);

    log_debug(ctx->logger, "CORE %d solicita ESCRIBIR_MEMORIA (PID %d, %d accesos físicos)", core_id, jid, cant_dfs);
    usleep(ctx->retardo_memoria * 1000);

    int frames_totales = ctx->tam_memoria / ctx->tam_pagina;
    pthread_mutex_lock(&ctx->m_paginacion);
    pthread_mutex_lock(&ctx->m_memoria_ram);
    for(int i = 0; i < cant_dfs; i++) {
        int df = buffer_read_int(reader);
        int tam = buffer_read_int(reader);
        void* datos = buffer_read_stream(reader, tam);

        if (df < 0 || tam < 0 || df + tam > ctx->tam_memoria) {
            log_error(ctx->logger, "Acceso fuera de rango en ESCRIBIR_MEMORIA (PID %d, df %d, tam %d)", jid, df, tam);
            free(datos);
            continue;
        }

        int marco = df / ctx->tam_pagina;
        if (marco >= 0 && marco < frames_totales) {
            t_pagina* pag = (t_pagina*)ctx->paginas_en_ram[marco];
            if (pag != NULL) {
                pag->uso = true;
                pag->modificado = true;
                pag->tiempo_carga = obtener_tiempo_actual();
            }
        }

        memcpy((char*)ctx->memoria_principal + df, datos, tam);
        log_info(ctx->logger, "## JID: %d - Escritura - Dir. Física: %d - Tamaño: %d", jid, df, tam);
        free(datos);
    }
    pthread_mutex_unlock(&ctx->m_memoria_ram);
    pthread_mutex_unlock(&ctx->m_paginacion);

    t_buffer* resp_buf = buffer_create();
    buffer_add_int(resp_buf, 1); 
    enviar_paquete(socket_cliente, ESCRIBIR_MEMORIA, resp_buf);
    buffer_destroy(resp_buf);

    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void procesar_asignar_espacio(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int pid = buffer_read_int(reader);
    int tamanio = buffer_read_int(reader);

    int res = asignar_espacio(ctx, pid, tamanio);
    if (res != -1) {
        enviar_codigo(socket_cliente, OPERACION_ASIGNAR_ESPACIO_EXITOSO);
        t_buffer* resp_buf = buffer_create();
        buffer_add_int(resp_buf, res); 
        enviar_paquete(socket_cliente, DIRECCION_ASIGNADA, resp_buf);
        buffer_destroy(resp_buf);
    } else {
        enviar_codigo(socket_cliente, OPERACION_ASIGNAR_ESPACIO_FALLIDO);
    }

    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void procesar_liberar_espacio(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int pid = buffer_read_int(reader);
    int dir_logica = buffer_read_int(reader);

    liberar_espacio(ctx, pid, dir_logica);

    enviar_codigo(socket_cliente, OPERACION_LIBERAR_ESPACIO_EXITOSO);

    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void procesar_finalizar_job(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int pid = buffer_read_int(reader);

    finalizar_job_en_memoria(ctx, pid);

    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

void procesar_deslockeo_paginas(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    int pid = buffer_read_int(reader);

    deslockear_paginas(ctx, pid);

    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}
