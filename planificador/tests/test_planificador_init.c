#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/planificador_init.h"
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

context(test_planificador_init) {
    describe("Pruebas de Inicializacion del Planificador") {

        it("validar_y_cargar_configuracion inicializa colas, mutexes y parametros") {
            FILE* f = fopen("/tmp/test_plani_init.config", "w");
            should_ptr(f) not be null;
            fputs("PUERTO_ESCUCHA=8000\n"
                  "IP_PLACA=127.0.0.1\n"
                  "PUERTO_PLACA=8001\n"
                  "IP_STORAGE=127.0.0.1\n"
                  "PUERTO_STORAGE=8002\n"
                  "ALGORITMO_PLANIFICACION=RR\n"
                  "RR_QUANTUM=50\n"
                  "HRRN_ALFA=0.6\n"
                  "ESTIMACION_INICIAL=100.0\n"
                  "GRADO_MULTIPROGRAMACION=4\n"
                  "PATH_DATOS=./datos\n"
                  "RETARDO_LOADER=0\n"
                  "PATH_REPORTES=./reportes\n"
                  "LOG_LEVEL=DEBUG\n", f);
            fclose(f);

            t_contexto_planificador ctx;
            memset(&ctx, 0, sizeof(t_contexto_planificador));

            inicializarConfiguracion(&ctx, "/tmp/test_plani_init.config");
            iniciarlizarControladoresDeSincronizacion(&ctx);
            inicializarListas(&ctx);

            should_string(ctx.algoritmo_planificacion) be equal to("RR");
            should_int(ctx.quantum) be equal to(50);
            should_int(ctx.grado_multiprogramacion) be equal to(4);
            should_ptr(ctx.cola_new) not be null;
            should_ptr(ctx.cola_ready) not be null;
            should_ptr(ctx.cola_exec) not be null;
            should_ptr(ctx.cola_blocked) not be null;
            should_ptr(ctx.cola_exit) not be null;

            list_destroy(ctx.cola_new);
            list_destroy(ctx.cola_ready);
            list_destroy(ctx.cola_exec);
            list_destroy(ctx.cola_blocked);
            list_destroy(ctx.cola_exit);
            list_destroy(ctx.cola_loader);
            list_destroy(ctx.cola_labeler);
            list_destroy(ctx.cola_logger);
            list_destroy(ctx.cores);
            log_destroy(ctx.logger);
            config_destroy(ctx.config);
            unlink("/tmp/test_plani_init.config");
            unlink("PLANIFICADOR.log");
        } end
    } end
}
