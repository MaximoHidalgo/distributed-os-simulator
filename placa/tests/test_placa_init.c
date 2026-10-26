#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/placa_init.h"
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

context(test_placa_init) {
    describe("Pruebas de Inicializacion del Entorno de Placa") {

        it("inicializar_entorno_placa carga y valida configuraciones correctamente") {
            FILE* f = fopen("/tmp/test_placa_init.config", "w");
            should_ptr(f) not be null;
            fputs("PUERTO_ESCUCHA=9000\n"
                  "TAM_MEMORIA=1024\n"
                  "TAM_PAGINA=64\n"
                  "ALGORITMO_REEMPLAZO=CLOCK-M\n"
                  "PATH_INSTRUCCIONES=./scripts\n"
                  "PATH_OFFLOAD=/tmp/test_init_offload.bin\n"
                  "TAM_OFFLOAD=2048\n"
                  "RETARDO_MEMORIA=0\n"
                  "RETARDO_OFFLOAD=0\n"
                  "LOG_LEVEL=DEBUG\n", f);
            fclose(f);

            t_contexto_placa ctx;
            memset(&ctx, 0, sizeof(t_contexto_placa));

            inicializar_entorno_placa(&ctx, "/tmp/test_placa_init.config");

            should_int(ctx.tam_memoria) be equal to(1024);
            should_int(ctx.tam_pagina) be equal to(64);
            should_int(ctx.tam_offload) be equal to(2048);
            should_string(ctx.algoritmo_reemplazo) be equal to("CLOCK-M");
            should_ptr(ctx.memoria_principal) not be null;
            should_ptr(ctx.archivo_offload) not be null;
            should_ptr(ctx.tablas_paginas) not be null;

            limpiar_paginacion(&ctx);
            limpiar_archivo_offload(&ctx);
            dictionary_destroy(ctx.instrucciones_por_pid);
            log_destroy(ctx.logger);
            config_destroy(ctx.config);
            unlink("/tmp/test_placa_init.config");
            unlink("/tmp/test_init_offload.bin");
            unlink("PLACA.log");
        } end
    } end
}
