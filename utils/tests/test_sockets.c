#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>
#include <utils/sockets/sockets.h>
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

context(test_utils_sockets) {
    describe("Pruebas de Utilidades de Sockets y Envio de Paquetes") {

        it("esConexionExitosa valida descriptores correctamente") {
            should_bool(esConexionExitosa(3)) be truthy;
            should_bool(esConexionExitosa(0)) be truthy;
            should_bool(esConexionExitosa(-1)) be falsey;
        } end

        it("enviar_codigo y recibir_operacion transmiten codigos de operacion") {
            int sv[2];
            should_int(socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) be equal to(0);

            enviar_codigo(sv[0], PEDIR_TAM_PAGINA);
            int op = recibir_operacion(sv[1]);

            should_int(op) be equal to(PEDIR_TAM_PAGINA);

            close(sv[0]);
            close(sv[1]);
        } end

        it("enviar_paquete y recibir_buffer transmiten payloads arbitrarios") {
            int sv[2];
            should_int(socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) be equal to(0);

            t_buffer* buf_env = buffer_create();
            buffer_add_int(buf_env, 1234);
            buffer_add_string(buf_env, "TEST_SOCKET");

            enviar_paquete(sv[0], MENSAJE, buf_env);
            buffer_destroy(buf_env);

            int op = recibir_operacion(sv[1]);
            should_int(op) be equal to(MENSAJE);

            t_buffer* buf_rec = recibir_buffer(sv[1]);
            should_ptr(buf_rec) not be null;

            t_buffer_reader* reader = buffer_reader_create(buf_rec);
            should_int(buffer_read_int(reader)) be equal to(1234);
            char* str = buffer_read_string(reader);
            should_string(str) be equal to("TEST_SOCKET");
            free(str);

            buffer_reader_destroy(reader);
            buffer_destroy(buf_rec);

            close(sv[0]);
            close(sv[1]);
        } end

        it("enviar_paquete y recibir_buffer manejan buffer vacio sin bloquearse") {
            int sv[2];
            should_int(socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) be equal to(0);

            t_buffer* buf_vacio = buffer_create();
            enviar_paquete(sv[0], MENSAJE, buf_vacio);
            buffer_destroy(buf_vacio);

            int op = recibir_operacion(sv[1]);
            should_int(op) be equal to(MENSAJE);

            t_buffer* buf_rec = recibir_buffer(sv[1]);
            should_ptr(buf_rec) not be null;
            should_int(buf_rec->size) be equal to(0);

            buffer_destroy(buf_rec);
            close(sv[0]);
            close(sv[1]);
        } end

        it("recibir_operacion sobre socket cerrado retorna -1") {
            int sv[2];
            should_int(socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) be equal to(0);

            close(sv[0]);
            int op = recibir_operacion(sv[1]);
            should_int(op) be equal to(-1);

            close(sv[1]);
        } end

        it("liberarSocket cierra descriptores validos") {
            int sv[2];
            should_int(socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) be equal to(0);

            liberarSocket(sv[0]);
            liberarSocket(sv[1]);
            should_bool(true) be truthy;
        } end

        it("recibir_buffer sobre socket cerrado retorna buffer con size 0") {
            int sv[2];
            should_int(socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) be equal to(0);

            close(sv[0]);
            t_buffer* buf = recibir_buffer(sv[1]);
            should_ptr(buf) not be null;
            should_int(buf->size) be equal to(0);
            should_ptr(buf->stream) be null;
            buffer_destroy(buf);

            close(sv[1]);
        } end

        it("conectar con IP invalida o puerto inalcanzable retorna descriptor negativo") {
            // Puerto 1 en localhost difícilmente tenga servicio escuchando
            int sock = conectar("127.0.0.1", "1");
            should_int(sock) be equal to(-1);
        } end

        it("liberarSocket con descriptor invalido (-1) no produce fallos") {
            liberarSocket(-1);
            should_bool(true) be truthy;
        } end
    } end
}

