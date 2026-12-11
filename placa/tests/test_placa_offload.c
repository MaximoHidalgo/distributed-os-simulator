#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/placa_offload.h"
#include <cspecs/cspec.h>

#ifdef __INTELLISENSE__
    #undef context
    #define context(name) void cspec_context_##name()
    #undef describe
    #define describe(desc) 
    #undef before
    #define before 
    #undef after
    #define after 
    #undef it
    #define it(desc) 
    #undef end
    #define end 
#endif

context(test_placa_offload) {
    describe("Pruebas del Archivo de Offload (SWAP)") {
        t_contexto_placa ctx;

        before {
            memset(&ctx, 0, sizeof(t_contexto_placa));
            ctx.logger = log_create("test_offload.log", "TEST_OFFLOAD", false, LOG_LEVEL_DEBUG);
            ctx.tam_pagina = 64;
            ctx.tam_offload = 512; // 8 bloques de 64 bytes
            ctx.path_offload = "/tmp/test_unit_offload.bin";

            inicializar_archivo_offload(&ctx);
        } end

        after {
            limpiar_archivo_offload(&ctx);
            unlink("/tmp/test_unit_offload.bin");
            log_destroy(ctx.logger);
            unlink("test_offload.log");
        } end

        it("inicializar_archivo_offload crea archivo con tamaño correcto") {
            should_ptr(ctx.archivo_offload) not be null;
            fseek(ctx.archivo_offload, 0, SEEK_END);
            long sz = ftell(ctx.archivo_offload);
            should_long(sz) be equal to(512L);
        } end

        it("escribir y leer bloque en offload preserva contenido intacto") {
            char buffer_escritura[64];
            memset(buffer_escritura, 'A', 64);
            buffer_escritura[63] = '\0';

            escribir_bloque_offload(&ctx, 2, buffer_escritura);

            char buffer_lectura[64];
            memset(buffer_lectura, 0, 64);
            leer_bloque_offload(&ctx, 2, buffer_lectura);

            should_string(buffer_lectura) be equal to(buffer_escritura);
        } end

        it("escritura y lectura en bloques extremos (bloque 0 y bloque 7)") {
            char buf_b0[64];
            memset(buf_b0, 0x11, 64);
            escribir_bloque_offload(&ctx, 0, buf_b0);

            char buf_b7[64];
            memset(buf_b7, 0x77, 64);
            escribir_bloque_offload(&ctx, 7, buf_b7);

            char leido0[64];
            leer_bloque_offload(&ctx, 0, leido0);
            should_int(memcmp(buf_b0, leido0, 64)) be equal to(0);

            char leido7[64];
            leer_bloque_offload(&ctx, 7, leido7);
            should_int(memcmp(buf_b7, leido7, 64)) be equal to(0);
        } end
    } end
}
