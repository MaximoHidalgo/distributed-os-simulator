#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/planificador_proceso_inicial.h"
#include "../src/planificador_core.h"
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

context(test_planificador_proceso_inicial) {
    describe("Pruebas del Proceso Inicial del Planificador") {
        t_contexto_planificador ctx;
        int sv[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_planificador));
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
            ctx.cores = list_create();
            pthread_mutex_init(&ctx.m_cores, NULL);
            t_core* core = malloc(sizeof(t_core));
            core->id = 0;
            core->socket = sv[0];
            core->libre = true;
            core->pid = -1;
            list_add(ctx.cores, core);
        } end

        after {
            list_destroy_and_destroy_elements(ctx.cores, free);
            pthread_mutex_destroy(&ctx.m_cores);
            close(sv[0]);
            close(sv[1]);
        } end

        it("comunicar_a_Core_proceso_inicial envia paquete ATENDER_PROCESO") {
            t_pcb_core proc;
            memset(&proc, 0, sizeof(t_pcb_core));
            proc.id_proceso = 0;

            comunicar_a_Core_proceso_inicial(proc, &ctx);

            int op = recibir_operacion(sv[1]);
            should_int(op) be equal to(ATENDER_PROCESO);

            t_buffer* buf = recibir_buffer(sv[1]);
            should_ptr(buf) not be null;
            should_int(buf->size) be equal to((int)sizeof(t_pcb_core));
            buffer_destroy(buf);
        } end
    } end
}
