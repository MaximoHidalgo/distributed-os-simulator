#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/storage_utils.h"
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

context(test_storage_utils) {
    describe("Pruebas de Utilidades e Inicializacion de Entorno de Storage") {

        it("inicializar_entorno_storage valida archivo config y levanta filesystem y journal") {
            const char* test_dir = "/tmp/test_storage_utils_env";
            char cmd[256];
            snprintf(cmd, sizeof(cmd), "mkdir -p %s", test_dir);
            int sys_ret = system(cmd);
            (void)sys_ret;

            FILE* f = fopen("/tmp/test_storage_utils.config", "w");
            should_ptr(f) not be null;
            fputs("PUERTO_ESCUCHA=8888\n"
                  "PATH_STORAGE=/tmp/test_storage_utils_env\n"
                  "CANT_BLOQUES=32\n"
                  "TAM_BLOQUE=64\n"
                  "BLOQUES_DIRECTORIO=2\n"
                  "RETARDO_ACCESO_BLOQUE=0\n"
                  "RETARDO_COMMIT=0\n"
                  "LOG_LEVEL=DEBUG\n", f);
            fclose(f);

            t_contexto_storage ctx;
            memset(&ctx, 0, sizeof(t_contexto_storage));

            inicializar_entorno_storage(&ctx, "/tmp/test_storage_utils.config");

            should_ptr(ctx.config) not be null;
            should_ptr(ctx.logger) not be null;
            should_ptr(ctx.filesystem) not be null;
            should_ptr(ctx.journal) not be null;

            filesystem_destruir(ctx.filesystem);
            journal_destruir(ctx.journal);
            log_destroy(ctx.logger);
            config_destroy(ctx.config);

            snprintf(cmd, sizeof(cmd), "rm -rf %s", test_dir);
            sys_ret = system(cmd);
            (void)sys_ret;
            unlink("/tmp/test_storage_utils.config");
            unlink("STORAGE.log");
        } end
    } end
}
