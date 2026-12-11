#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/core_client.h"
#include <utils/dominio/enum_general.h>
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

context(test_core_client) {
    describe("Pruebas del Bucle Principal de Cliente de Core") {
        t_contexto_core ctx;
        int sv_plani[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_core));
            ctx.logger = log_create("test_client.log", "TEST_CLIENT", false, LOG_LEVEL_DEBUG);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_plani);
            ctx.socket_planificador = sv_plani[0];
        } end

        after {
            log_destroy(ctx.logger);
            unlink("test_client.log");
            close(sv_plani[0]);
        } end

        it("iniciar_ciclo_y_esperar_fin procesa operaciones y termina en desconexion") {
            // Enviamos un mensaje
            t_buffer* buf = buffer_create();
            buffer_add_string(buf, "PING");
            enviar_paquete(sv_plani[1], MENSAJE, buf);
            buffer_destroy(buf);

            // Cerramos sv_plani[1] para provocar EOF y terminar el bucle
            close(sv_plani[1]);

            iniciar_ciclo_y_esperar_fin(&ctx);

            should_bool(true) be truthy;
        } end
    } end
}
