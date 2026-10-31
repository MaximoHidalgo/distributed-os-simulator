#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/placa_consola.h"
#include "../src/placa_paginacion.h"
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

context(test_placa_consola) {
    describe("Pruebas de Funciones y Metricas de la Consola de Placa") {
        t_contexto_placa ctx;

        before {
            memset(&ctx, 0, sizeof(t_contexto_placa));
            ctx.logger = log_create("test_pconsola.log", "TEST_PCONSOLA", false, LOG_LEVEL_DEBUG);
            ctx.tam_memoria = 256;      // 4 frames
            ctx.tam_pagina = 64;
            ctx.tam_offload = 512;      // 8 bloques
            ctx.path_offload = "/tmp/test_consola_offload.bin";
            ctx.algoritmo_reemplazo = "CLOCK-M";

            inicializar_archivo_offload(&ctx);
            inicializar_paginacion(&ctx);
        } end

        after {
            limpiar_paginacion(&ctx);
            limpiar_archivo_offload(&ctx);
            unlink("/tmp/test_consola_offload.bin");
            log_destroy(ctx.logger);
            unlink("test_pconsola.log");
        } end

        it("Calculo de frames libres y ocupados en memoria") {
            int frames_totales = ctx.tam_memoria / ctx.tam_pagina;
            should_int(frames_totales) be equal to(4);

            int frames_libres = 0;
            for (int i = 0; i < frames_totales; i++) {
                if (!bitarray_test_bit(ctx.frames_libres, i)) frames_libres++;
            }
            should_int(frames_libres) be equal to(4);

            // Marcamos un frame como ocupado
            bitarray_set_bit(ctx.frames_libres, 0);

            frames_libres = 0;
            for (int i = 0; i < frames_totales; i++) {
                if (!bitarray_test_bit(ctx.frames_libres, i)) frames_libres++;
            }
            should_int(frames_libres) be equal to(3);
        } end

        it("Calculo de bloques libres y ocupados en offload") {
            int bloques_totales = ctx.tam_offload / ctx.tam_pagina;
            should_int(bloques_totales) be equal to(8);

            int offload_libres = 0;
            for (int i = 0; i < bloques_totales; i++) {
                if (!bitarray_test_bit(ctx.offload_libres, i)) offload_libres++;
            }
            should_int(offload_libres) be equal to(8);
        } end
    } end
}
