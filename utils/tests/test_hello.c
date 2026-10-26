#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <commons/config.h>
#include <commons/log.h>
#include <utils/hello/hello.h>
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

context(test_utils_hello) {
    describe("Pruebas de Funciones Auxiliares de Hello y Handshake") {

        it("saludar no produce fallos de ejecucion") {
            saludar("TEST_RUNNER");
            should_bool(true) be truthy;
        } end

        it("preparacionConfig y preparacionLogger cargan archivos correctamente") {
            FILE* f = fopen("/tmp/test_hello.config", "w");
            should_ptr(f) not be null;
            fputs("IP=127.0.0.1\nPUERTO=8000\nLOG_LEVEL=DEBUG\n", f);
            fclose(f);

            t_config* cfg = NULL;
            t_log* log = NULL;

            preparacionBasica_config_logger(&cfg, "/tmp/test_hello.config", &log, "TEST_HELLO");

            should_ptr(cfg) not be null;
            should_ptr(log) not be null;
            should_string(config_get_string_value(cfg, "IP")) be equal to("127.0.0.1");
            should_int(config_get_int_value(cfg, "PUERTO")) be equal to(8000);

            config_destroy(cfg);
            log_destroy(log);
            unlink("/tmp/test_hello.config");
            unlink("TEST_HELLO.log");
        } end

        it("realizar_handshake y recibir_handshake intercambian datos correctamente mediante sockets") {
            int sv[2];
            should_int(socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) be equal to(0);

            int modulo_enviado = CORE;
            int opcional_enviado = 3;

            t_buffer* payload = buffer_create();
            buffer_add_int(payload, modulo_enviado);
            buffer_add_int(payload, opcional_enviado);
            enviar_paquete(sv[0], HANDSHAKE, payload);
            buffer_destroy(payload);

            int modulo_recibido = -1;
            int opcional_recibido = -1;
            bool ok = recibir_handshake(sv[1], &modulo_recibido, &opcional_recibido);

            should_bool(ok) be truthy;
            should_int(modulo_recibido) be equal to(CORE);
            should_int(opcional_recibido) be equal to(3);

            close(sv[0]);
            close(sv[1]);
        } end

        it("realizar_handshake detecta desconexion inmediata del par") {
            #include <signal.h>
            signal(SIGPIPE, SIG_IGN);
            int sv[2];
            should_int(socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) be equal to(0);

            close(sv[1]);

            int res = realizar_handshake(sv[0], CORE, 1);
            should_int(res) be equal to(HANDSHAKE_FALLIDO);

            close(sv[0]);
        } end
    } end
}
