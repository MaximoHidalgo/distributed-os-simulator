#include "mmu.h"
#include <utils/sockets/sockets.h>
#include <stdlib.h>

static int solicitar_marco_placa(t_contexto_core* ctx, uint32_t jid, uint32_t nro_pagina) {
    t_buffer* buffer = buffer_create();
    buffer_add_int(buffer, jid);
    buffer_add_int(buffer, nro_pagina);
    enviar_paquete(ctx->socket_placa, PEDIR_MARCO, buffer);
    buffer_destroy(buffer); // Bugfix: originally buffer was not destroyed
    
    int respuesta = recibir_operacion(ctx->socket_placa);
    if (respuesta <= 0) {
        ctx->error_comunicacion = true;
        return MMU_ERROR_COMUNICACION;
    }
    if (respuesta == PAGE_FAULT) {
        log_info(ctx->logger, "## JID: %d - Page Fault - Página: %d", jid, nro_pagina);
        ctx->pagina_fault = nro_pagina;
        return MMU_PAGE_FAULT;
    }
    if (respuesta != PEDIR_MARCO) {
        ctx->error_comunicacion = true;
        return MMU_ERROR_COMUNICACION;
    }

    t_buffer* buffer_resp = recibir_buffer(ctx->socket_placa);
    if (buffer_resp == NULL) {
        ctx->error_comunicacion = true;
        return MMU_ERROR_COMUNICACION;
    }
    t_buffer_reader* reader = buffer_reader_create(buffer_resp);
    int marco = buffer_read_int(reader); // Cambio uint32_t a int para comparar con -1
    buffer_reader_destroy(reader);
    buffer_destroy(buffer_resp);

    if (marco == -1) {
        log_info(ctx->logger, "## JID: %d - Page Fault - Página: %d", jid, nro_pagina);
        ctx->pagina_fault = nro_pagina;
        return MMU_PAGE_FAULT;
    }

    return marco;
}

int mmu_traducir(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t tam_pagina, uint32_t* dir_fisica) {
    uint32_t nro_pagina = dir_logica / tam_pagina;
    uint32_t desplazamiento = dir_logica % tam_pagina;

    int marco = solicitar_marco_placa(ctx, jid, nro_pagina);
    if (marco < 0) return marco; // Page fault (-1) o error de comunicación (-2)

    ctx->paginas_lockeadas = true;
    *dir_fisica = (marco * tam_pagina) + desplazamiento;
    log_info(ctx->logger, "MMU Traducida - Logica: %d -> Fisica: %d", dir_logica, *dir_fisica);
    return 0;
}

t_list* traducir_rango_logico(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t tam_total, uint32_t tam_pagina) {
    ctx->error_comunicacion = false;
    t_list* lista_fisicas = list_create();
    uint32_t bytes_restantes = tam_total;
    uint32_t dir_logica_actual = dir_logica;
    
    while (bytes_restantes > 0) {
        uint32_t dir_fisica_actual;
        
        // Intentar traducir la pagina actual
        int res_trad = mmu_traducir(ctx, jid, dir_logica_actual, tam_pagina, &dir_fisica_actual);
        if (res_trad < 0) {
            if (res_trad == MMU_ERROR_COMUNICACION) {
                ctx->error_comunicacion = true;
            }
            // Page fault o error de comunicación: limpiamos y cortamos todo
            list_destroy_and_destroy_elements(lista_fisicas, free);
            return NULL; 
        }
        
        // Calcular cuandos bytes puedo leer en esta página sin caerme
        uint32_t desplazamiento = dir_logica_actual % tam_pagina;
        uint32_t bytes_en_esta_pagina = tam_pagina - desplazamiento;
        uint32_t bytes_a_operar = (bytes_restantes < bytes_en_esta_pagina) ? bytes_restantes : bytes_en_esta_pagina;
        
        // Guardar la traduccion
        t_traduccion_fisica* traduccion = malloc(sizeof(t_traduccion_fisica));
        traduccion->dir_fisica = dir_fisica_actual;
        traduccion->tam_a_leer = bytes_a_operar;
        list_add(lista_fisicas, traduccion);
        
        // Avanzar punteros
        bytes_restantes -= bytes_a_operar;
        dir_logica_actual += bytes_a_operar;
    }
    
    return lista_fisicas;
}

static int solicitar_lectura_placa(t_contexto_core* ctx, uint32_t jid, t_list* fisicas, void* dest) {
    t_buffer* buf = buffer_create();
    buffer_add_int(buf, jid);
    buffer_add_int(buf, list_size(fisicas));
    for(int i = 0; i < list_size(fisicas); i++) {
        t_traduccion_fisica* t = list_get(fisicas, i);
        buffer_add_int(buf, t->dir_fisica);
        buffer_add_int(buf, t->tam_a_leer);
        log_info(ctx->logger, "## JID: %u - Acción: Lectura - Dirección Física: %u - Tamaño: %u",
                 jid, t->dir_fisica, t->tam_a_leer);
    }
    
    enviar_paquete(ctx->socket_placa, LEER_MEMORIA, buf);
    buffer_destroy(buf);
    
    int op = recibir_operacion(ctx->socket_placa);
    if (op == LEER_MEMORIA) {
        t_buffer* resp = recibir_buffer(ctx->socket_placa);
        if (resp == NULL) {
            ctx->error_comunicacion = true;
            return MMU_ERROR_COMUNICACION;
        }
        t_buffer_reader* r = buffer_reader_create(resp);
        int total_leido = buffer_read_int(r);
        void* datos = buffer_read_stream(r, total_leido);
        memcpy(dest, datos, total_leido);
        free(datos);
        buffer_reader_destroy(r);
        buffer_destroy(resp);
        return 0;
    }
    ctx->error_comunicacion = true;
    return MMU_ERROR_COMUNICACION;
}

int mmu_leer_memoria(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t size, void* dest) {
    uint32_t tam_pagina = ctx->tam_pagina;
    t_list* fisicas = traducir_rango_logico(ctx, jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return ctx->error_comunicacion ? MMU_ERROR_COMUNICACION : MMU_PAGE_FAULT;
    
    int res = solicitar_lectura_placa(ctx, jid, fisicas, dest);
    
    list_destroy_and_destroy_elements(fisicas, free);
    return res;
}

static int solicitar_escritura_placa(t_contexto_core* ctx, uint32_t jid, t_list* fisicas, void* src) {
    t_buffer* buf = buffer_create();
    buffer_add_int(buf, jid);
    buffer_add_int(buf, list_size(fisicas));
    int offset = 0;
    for(int i = 0; i < list_size(fisicas); i++) {
        t_traduccion_fisica* t = list_get(fisicas, i);
        buffer_add_int(buf, t->dir_fisica);
        buffer_add_int(buf, t->tam_a_leer);
        buffer_add_stream(buf, src + offset, t->tam_a_leer);
        log_info(ctx->logger, "## JID: %u - Acción: Escritura - Dirección Física: %u - Tamaño: %u",
                 jid, t->dir_fisica, t->tam_a_leer);
        offset += t->tam_a_leer;
    }
    
    enviar_paquete(ctx->socket_placa, ESCRIBIR_MEMORIA, buf);
    buffer_destroy(buf);
    
    int op = recibir_operacion(ctx->socket_placa);
    if (op == ESCRIBIR_MEMORIA) {
        t_buffer* resp = recibir_buffer(ctx->socket_placa);
        if (resp == NULL) {
            ctx->error_comunicacion = true;
            return MMU_ERROR_COMUNICACION;
        }
        t_buffer_reader* r = buffer_reader_create(resp);
        buffer_read_int(r); // ok
        buffer_reader_destroy(r);
        buffer_destroy(resp);
        return 0;
    }
    ctx->error_comunicacion = true;
    return MMU_ERROR_COMUNICACION;
}

int mmu_escribir_memoria(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t size, void* src) {
    uint32_t tam_pagina = ctx->tam_pagina;
    t_list* fisicas = traducir_rango_logico(ctx, jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return ctx->error_comunicacion ? MMU_ERROR_COMUNICACION : MMU_PAGE_FAULT;
    
    int res = solicitar_escritura_placa(ctx, jid, fisicas, src);
    
    list_destroy_and_destroy_elements(fisicas, free);
    return res;
}