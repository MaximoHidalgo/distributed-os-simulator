#include "mmu.h"
#include "utils/sockets.h"
#include <stdlib.h>

int mmu_traducir(t_cpu_context* ctx, uint32_t jid, uint32_t dir_logica, uint32_t tam_pagina, uint32_t* dir_fisica) {
    uint32_t nro_pagina = dir_logica / tam_pagina;
    uint32_t desplazamiento = dir_logica % tam_pagina;

    // TODO: Aca iria la peticion a la Placa preguntando por el marco (Frame) de esta pagina.
    // Ej: enviar_peticion_marco(ctx->socket_placa, jid, nro_pagina);
    // int respuesta = recibir_operacion(ctx->socket_placa);
    // int marco = extraer_marco(ctx->socket_placa);
    
    // Si la placa responde PAGE FAULT:
    // log_info(ctx->logger, "Page Fault JID: %d - Pagina: %d", jid, nro_pagina);
    // return -1;
    
    // [MOCK PROVISORIO]: Simulamos que el nro_marco = nro_pagina
    uint32_t marco = nro_pagina; 

    *dir_fisica = (marco * tam_pagina) + desplazamiento;
    log_info(ctx->logger, "MMU Traducida - Logica: %d -> Fisica: %d", dir_logica, *dir_fisica);
    return 0;
}

t_list* traducir_rango_logico(t_cpu_context* ctx, uint32_t jid, uint32_t dir_logica, uint32_t tam_total, uint32_t tam_pagina) {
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