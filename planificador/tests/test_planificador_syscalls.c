#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/planificador_syscalls.h"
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

context(test_planificador_syscalls) {
    describe("Pruebas de Syscalls y Temporizador de Quantum en Planificador") {
        t_contexto_planificador ctx;
        int sv[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_planificador));
            ctx.logger = log_create("test_psys.log", "TEST_PSYS", false, LOG_LEVEL_DEBUG);
            ctx.quantum = 10; // 10 ms para test rápido
            ctx.cores = list_create();

            socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
            t_core* core = malloc(sizeof(t_core));
            core->id = 0;
            core->socket = sv[0];
            core->libre = false;
            core->pid = 77;
            core->dispatch_id = 1;
            list_add(ctx.cores, core);
            pthread_mutex_init(&ctx.m_cores, NULL);
        } end

        after {
            pthread_mutex_destroy(&ctx.m_cores);
            list_destroy_and_destroy_elements(ctx.cores, free);
            close(sv[0]);
            close(sv[1]);
            log_destroy(ctx.logger);
            unlink("test_psys.log");
        } end

        it("hilo_timer_quantum envia FIN_QUANTUM si el proceso sigue ejecutando en el core") {
            t_argumentos_quantum* args = malloc(sizeof(t_argumentos_quantum));
            args->ctx = &ctx;
            args->core_id = 0;
            args->pid = 77;
            args->dispatch_id = 1;

            hilo_timer_quantum(args);

            int op = recibir_operacion(sv[1]);
            should_int(op) be equal to(FIN_QUANTUM);
        } end

        it("hilo_timer_quantum no envia interrupcion si el proceso ya desocupo el core") {
            marcar_core_libre(&ctx, 0);

            t_argumentos_quantum* args = malloc(sizeof(t_argumentos_quantum));
            args->ctx = &ctx;
            args->core_id = 0;
            args->pid = 77;
            args->dispatch_id = 1;

            hilo_timer_quantum(args);

            // Verificamos que el socket sigue vacio
            int val;
            ssize_t n = recv(sv[1], &val, sizeof(int), MSG_DONTWAIT);
            should_bool(n < 0) be truthy;
        } end
    } end
}
