#include "placa_paginacion.h"
#include <math.h>
#include <string.h>

void inicializar_paginacion(t_contexto_placa* ctx) {
    // 1. Reservar Memoria Principal (RAM)
    ctx->memoria_principal = malloc(ctx->tam_memoria);
    if (!ctx->memoria_principal) {
        log_error(ctx->logger, "Fallo al reservar Memoria Principal");
        exit(EXIT_FAILURE);
    }
    memset(ctx->memoria_principal, 0, ctx->tam_memoria);

    // 2. Inicializar Bitarray de Marcos (RAM)
    int frames_totales = ctx->tam_memoria / ctx->tam_pagina;
    int bytes_bitarray_mem = (int)ceil((double)frames_totales / 8.0);
    ctx->bitarray_mem_raw = malloc(bytes_bitarray_mem);
    memset(ctx->bitarray_mem_raw, 0, bytes_bitarray_mem); // 0 = libre
    ctx->frames_libres = bitarray_create_with_mode(ctx->bitarray_mem_raw, bytes_bitarray_mem, LSB_FIRST);

    // 3. Inicializar Bitarray de Offload
    int bloques_totales = ctx->tam_offload / ctx->tam_pagina;
    int bytes_bitarray_off = (int)ceil((double)bloques_totales / 8.0);
    ctx->bitarray_off_raw = malloc(bytes_bitarray_off);
    memset(ctx->bitarray_off_raw, 0, bytes_bitarray_off); // 0 = libre
    ctx->offload_libres = bitarray_create_with_mode(ctx->bitarray_off_raw, bytes_bitarray_off, LSB_FIRST);

    // 4. Inicializar diccionario de tablas de paginas
    ctx->tablas_paginas = dictionary_create();

    log_info(ctx->logger, "Paginacion inicializada. Marcos RAM: %d | Bloques Offload: %d", frames_totales, bloques_totales);
}

void limpiar_paginacion(t_contexto_placa* ctx) {
    if (ctx->memoria_principal) free(ctx->memoria_principal);
    
    if (ctx->frames_libres) bitarray_destroy(ctx->frames_libres);
    if (ctx->bitarray_mem_raw) free(ctx->bitarray_mem_raw);

    if (ctx->offload_libres) bitarray_destroy(ctx->offload_libres);
    if (ctx->bitarray_off_raw) free(ctx->bitarray_off_raw);

    // [TODO] iterar el diccionario y destruir la lista de paginas de cada job
    if (ctx->tablas_paginas) dictionary_destroy(ctx->tablas_paginas);
}
