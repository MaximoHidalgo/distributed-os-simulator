#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/core_init.h"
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

context(test_core_init) {
    describe("Pruebas de Inicializacion del Entorno de Core") {

        it("inicializar_entorno_core carga parametros y crea logger") {
            FILE* f = fopen("/tmp/test_core_init.config", "w");
            should_ptr(f) not be null;
            fputs("IP_PLANIFICADOR=127.0.0.1\n"
                  "PUERTO_PLANIFICADOR=9000\n"
                  "IP_PLACA=127.0.0.1\n"
                  "PUERTO_PLACA=9001\n"
                  "LOG_LEVEL=DEBUG\n", f);
            fclose(f);

            t_contexto_core ctx;
            memset(&ctx, 0, sizeof(t_contexto_core));

            inicializar_entorno_core(&ctx, "/tmp/test_core_init.config", 2);

            should_int(ctx.id_core) be equal to(2);
            should_ptr(ctx.config) not be null;
            should_ptr(ctx.logger) not be null;
            should_string(config_get_string_value(ctx.config, "PUERTO_PLANIFICADOR")) be equal to("9000");
            should_string(config_get_string_value(ctx.config, "PUERTO_PLACA")) be equal to("9001");

            finalizar_entorno_core(&ctx);
            should_ptr(ctx.config) be null;
            should_ptr(ctx.logger) be null;
            should_int(ctx.socket_planificador) be equal to(-1);
            should_int(ctx.socket_placa) be equal to(-1);
            unlink("/tmp/test_core_init.config");
            unlink("CORE_2.log");
        } end
    } end
}
