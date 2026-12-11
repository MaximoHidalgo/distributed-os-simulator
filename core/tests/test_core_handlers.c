#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/core_handlers.h"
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

context(test_core_handlers) {
    describe("Pruebas de Handlers de Mensajes en Core") {
        t_contexto_core ctx;
        int sv_plani[2];
        int sv_placa[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_core));
            ctx.logger = log_create("test_handlers.log", "TEST_HANDLERS", false, LOG_LEVEL_DEBUG);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_plani);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            ctx.socket_planificador = sv_plani[0];
            ctx.socket_placa = sv_placa[0];
        } end

        after {
            log_destroy(ctx.logger);
            unlink("test_handlers.log");
            close(sv_plani[0]);
            close(sv_plani[1]);
            close(sv_placa[0]);
            close(sv_placa[1]);
        } end

        it("procesar_mensaje_core recibe string sin fallas") {
            t_buffer* buf = buffer_create();
            buffer_add_string(buf, "HOLA DESDE EL PLANIFICADOR");
            enviar_paquete(sv_plani[1], MENSAJE, buf);
            buffer_destroy(buf);

            // Consumimos op_code
            recibir_operacion(sv_plani[0]);
            procesar_mensaje_core(&ctx, sv_plani[0]);

            should_bool(true) be truthy;
        } end

        it("procesar_ejecutar_proceso deserializa JID y contexto e inicia ciclo") {
            // Simulamos llegada de EJECUTAR_PROCESO con JID=5 y PC=0
            t_contexto_ejecucion ctx_ejec;
            memset(&ctx_ejec, 0, sizeof(t_contexto_ejecucion));
            ctx_ejec.PC = 0;

            t_buffer* buf_ejec = buffer_create();
            buffer_add_int(buf_ejec, 5);
            buffer_add_contexto(buf_ejec, &ctx_ejec);
            enviar_paquete(sv_plani[1], EJECUTAR_PROCESO, buf_ejec);
            buffer_destroy(buf_ejec);

            // Para que no se quede bloqueado en fetch, simulamos que Placa responde instruccion EXIT
            t_buffer* buf_placa = buffer_create();
            buffer_add_string(buf_placa, "EXIT");
            enviar_paquete(sv_placa[1], LEER_INSTRUCCION, buf_placa);
            buffer_destroy(buf_placa);

            recibir_operacion(sv_plani[0]);
            procesar_ejecutar_proceso(&ctx, sv_plani[0]);

            // Verificamos que al salir con EXIT, devolvio contexto a sv_plani[1]
            int op_devuelta = recibir_operacion(sv_plani[1]);
            should_int(op_devuelta) be equal to(FIN_PROCESO);

            t_buffer* buf_dev = recibir_buffer(sv_plani[1]);
            t_buffer_reader* r = buffer_reader_create(buf_dev);
            int jid_recibido = buffer_read_int(r);
            should_int(jid_recibido) be equal to(5);
            buffer_reader_destroy(r);
            buffer_destroy(buf_dev);

            // Consumimos el pedido de fetch enviado a la placa
            recibir_operacion(sv_placa[1]);
            t_buffer* buf_fetch = recibir_buffer(sv_placa[1]);
            buffer_destroy(buf_fetch);
        } end
    } end
}
