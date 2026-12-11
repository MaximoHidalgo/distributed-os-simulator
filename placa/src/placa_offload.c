#include "placa_offload.h"

void inicializar_archivo_offload(t_contexto_placa* ctx) {
    char comando[512];
    snprintf(comando, sizeof(comando), "mkdir -p $(dirname %s)", ctx->path_offload);
    int ret = system(comando);
    if (ret != 0) {
        log_warning(ctx->logger, "No se pudo asegurar la creacion del directorio para offload: %s", ctx->path_offload);
    }
    
    ctx->archivo_offload = fopen(ctx->path_offload, "wb+");
    
    if (ctx->archivo_offload == NULL) {
        log_error(ctx->logger, "No se pudo crear el archivo de Offload en %s", ctx->path_offload);
        exit(EXIT_FAILURE);
    }

    // Inicializamos el archivo truncándolo al tamaño especificado
    fseek(ctx->archivo_offload, ctx->tam_offload - 1, SEEK_SET);
    fputc('\0', ctx->archivo_offload);
    fflush(ctx->archivo_offload);
    
    log_info(ctx->logger, "Archivo de Offload inicializado con exito. Path: %s | Tamanio: %d", ctx->path_offload, ctx->tam_offload);
}

void leer_bloque_offload(t_contexto_placa* ctx, int numero_bloque, void* destino) {
    pthread_mutex_lock(&ctx->m_offload_file);
    fseek(ctx->archivo_offload, numero_bloque * ctx->tam_pagina, SEEK_SET);
    fread(destino, 1, ctx->tam_pagina, ctx->archivo_offload);
    pthread_mutex_unlock(&ctx->m_offload_file);
}

void escribir_bloque_offload(t_contexto_placa* ctx, int numero_bloque, void* buffer) {
    pthread_mutex_lock(&ctx->m_offload_file);
    fseek(ctx->archivo_offload, numero_bloque * ctx->tam_pagina, SEEK_SET);
    fwrite(buffer, 1, ctx->tam_pagina, ctx->archivo_offload);
    fflush(ctx->archivo_offload);
    pthread_mutex_unlock(&ctx->m_offload_file);
}

void limpiar_archivo_offload(t_contexto_placa* ctx) {
    if (ctx->archivo_offload != NULL) {
        fclose(ctx->archivo_offload);
    }
}
