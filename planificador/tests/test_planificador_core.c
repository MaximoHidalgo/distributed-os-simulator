#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../src/planificador_core.h"
#include <cspecs/cspec.h>

#ifdef __INTELLISENSE__
    #undef context
    #define context(name) void cspec_context_##name()
    #undef describe
    #define describe(desc)
    #undef it
    #define it(desc)
    #undef end
    #define end
#endif

static int respuesta_handshake_para_core_id(int core_id) {
    int sockets[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) != 0) return -1;

    t_contexto_planificador ctx;
    memset(&ctx, 0, sizeof(ctx));

    t_hilo_cliente* hilo_info = malloc(sizeof(t_hilo_cliente));
    if (hilo_info == NULL) {
        close(sockets[0]);
        close(sockets[1]);
        return -1;
    }
    hilo_info->ctx = &ctx;
    hilo_info->socket_cliente = sockets[0];

    t_buffer* handshake = buffer_create();
    buffer_add_int(handshake, CORE);
    buffer_add_int(handshake, core_id);
    enviar_paquete(sockets[1], HANDSHAKE, handshake);
    buffer_destroy(handshake);

    atender_core(hilo_info);
    int respuesta = recibir_operacion(sockets[1]);
    close(sockets[1]);
    return respuesta;
}

context(test_planificador_core) {
    describe("Validación de conexiones CORE") {
        it("rechaza un core_id negativo") {
            int respuesta = respuesta_handshake_para_core_id(-1);
            should_int(respuesta) be equal to(HANDSHAKE_FALLIDO);
        } end

        it("registra cores con ID mayor a diez en la lista dinámica") {
            t_contexto_planificador ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.cores = list_create();
            pthread_mutex_init(&ctx.m_cores, NULL);
            int sockets[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sockets);

            bool registrado = registrar_core(&ctx, 42, sockets[0]);
            int core_id = obtener_core_libre(&ctx);
            t_buffer* buffer = buffer_create();
            buffer_add_int(buffer, 900);
            uint64_t dispatch_id = 0;
            bool despachado = despachar_proceso_a_core(&ctx, core_id, 900, buffer, &dispatch_id);
            buffer_destroy(buffer);
            int op_code = recibir_operacion(sockets[1]);
            t_buffer* recibido = recibir_buffer(sockets[1]);
            t_buffer_reader* reader = buffer_reader_create(recibido);
            int pid = buffer_read_int(reader);
            buffer_reader_destroy(reader);
            buffer_destroy(recibido);
            t_core* core = list_get(ctx.cores, 0);

            should_bool(registrado) be truthy;
            should_int(core_id) be equal to(42);
            should_bool(despachado) be truthy;
            should_int(op_code) be equal to(EJECUTAR_PROCESO);
            should_int(pid) be equal to(900);
            should_bool(!core->libre) be truthy;
            should_int(core->pid) be equal to(900);

            desconectar_core(&ctx, 42, sockets[0]);
            should_int(list_size(ctx.cores)) be equal to(0);

            list_destroy_and_destroy_elements(ctx.cores, free);
            pthread_mutex_destroy(&ctx.m_cores);
            close(sockets[0]);
            close(sockets[1]);
        } end
    } end
}
