#include "mmu.h"
#include "utils/sockets.h"
#include <stdlib.h>

int mmu_traducir(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t tam_pagina, uint32_t* dir_fisica) {
    uint32_t nro_pagina = dir_logica / tam_pagina;
    uint32_t desplazamiento = dir_logica % tam_pagina;

    // Pedir marco a la Placa
    t_buffer* buffer = buffer_create();
    buffer_add_int(buffer, jid);
    buffer_add_int(buffer, nro_pagina);
    enviar_paquete(ctx->socket_placa, PEDIR_MARCO, buffer);
    
    int respuesta = recibir_operacion(ctx->socket_placa);
    if(respuesta == PAGE_FAULT) {
        log_info(ctx->logger, "Page Fault JID: %d - Pagina: %d", jid, nro_pagina);
        ctx->pagina_fault = nro_pagina;
        return -1;
    }
    
    t_buffer* buffer_resp = recibir_buffer(ctx->socket_placa);
    t_buffer_reader* reader = buffer_reader_create(buffer_resp);
    uint32_t marco = buffer_read_int(reader);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer_resp);

    *dir_fisica = (marco * tam_pagina) + desplazamiento;
    log_info(ctx->logger, "MMU Traducida - Logica: %d -> Fisica: %d", dir_logica, *dir_fisica);
    return 0;
}

t_list* traducir_rango_logico(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t tam_total, uint32_t tam_pagina) {
    t_list* lista_fisicas = list_create();
    uint32_t bytes_restantes = tam_total;
    uint32_t dir_logica_actual = dir_logica;
    
    while (bytes_restantes > 0) {
        uint32_t dir_fisica_actual;
        
        // Intentar traducir la pagina actual
        if (mmu_traducir(ctx, jid, dir_logica_actual, tam_pagina, &dir_fisica_actual) == -1) {
            // Page fault! Limpiamos y cortamos todo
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

int mmu_leer_memoria(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t size, void* dest) {
    uint32_t tam_pagina = 1024; // TODO: Deberia venir del handshake con Placa
    t_list* fisicas = traducir_rango_logico(ctx, jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return -1; // Page Fault
    
    // Acá iría la lógica de red para enviar OP_CODE LEER_MEMORIA a la Placa
    // enviando (JID, fisicas) y esperando la respuesta.
    // [MOCK PROVISORIO]: Solo rellenamos dest con ceros para simular lectura limpia
    memset(dest, 0, size);
    
    list_destroy_and_destroy_elements(fisicas, free);
    return 0;
}

int mmu_escribir_memoria(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t size, void* src) {
    uint32_t tam_pagina = 1024; // TODO: Deberia venir del handshake con Placa
    t_list* fisicas = traducir_rango_logico(ctx, jid, dir_logica, size, tam_pagina);
    if (fisicas == NULL) return -1; // Page Fault
    
    // [MOCK PROVISORIO]: Lógica de red para enviar OP_CODE ESCRIBIR_MEMORIA
    // enviando (JID, fisicas, src) y esperando confirmacion.
    
    list_destroy_and_destroy_elements(fisicas, free);
    return 0;
}