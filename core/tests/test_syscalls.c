#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/syscalls.h"
#include "../src/ciclo_instruccion.h"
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

context(test_core_syscalls) {
    describe("Pruebas de Syscalls en Core") {
        t_contexto_core ctx;
        t_job_actual job;
        t_contexto_ejecucion ctx_ejec;
        int sv_plani[2];
        int sv_placa[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_core));
            ctx.logger = log_create("test_sys.log", "TEST_SYS", false, LOG_LEVEL_DEBUG);

            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_plani);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            ctx.socket_planificador = sv_plani[0];
            ctx.socket_placa = sv_placa[0];
            ctx.tam_pagina = 64;

            memset(&job, 0, sizeof(t_job_actual));
            memset(&ctx_ejec, 0, sizeof(t_contexto_ejecucion));
            job.jid = 10;
            job.ctx_ejecucion = &ctx_ejec;
        } end

        after {
            log_destroy(ctx.logger);
            unlink("test_sys.log");
            close(sv_plani[0]);
            close(sv_plani[1]);
            close(sv_placa[0]);
            close(sv_placa[1]);
        } end

        it("syscall_alloc exitoso asigna direccion logica a registro") {
            // Simulamos respuesta HANDSHAKE_EXITOSO con dir_logica = 128
            t_buffer* resp = buffer_create();
            buffer_add_int(resp, 128);
            enviar_paquete(sv_plani[1], HANDSHAKE_EXITOSO, resp);
            buffer_destroy(resp);

            t_instruccion instr = { "ALLOC", "AX", "64", NULL, NULL };
            int desalojo = syscall_alloc(&instr, &job, &ctx);

            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.AX) be equal to(128L);

            // Consumimos el pedido enviado por ALLOC
            recibir_operacion(sv_plani[1]);
            t_buffer* sol = recibir_buffer(sv_plani[1]);
            buffer_destroy(sol);
        } end

        it("syscall_alloc con error retorna desalojo por falta de memoria") {
            // Planificador responde error (HANDSHAKE_FALLIDO)
            enviar_codigo(sv_plani[1], HANDSHAKE_FALLIDO);

            t_instruccion instr = { "ALLOC", "AX", "1024", NULL, NULL };
            int desalojo = syscall_alloc(&instr, &job, &ctx);

            should_int(desalojo) be equal to(DESALOJO_EXIT);

            recibir_operacion(sv_plani[1]);
            t_buffer* sol = recibir_buffer(sv_plani[1]);
            buffer_destroy(sol);
        } end

        it("syscall_free envia pedido de liberacion al planificador") {
            ctx_ejec.BX = 256;
            t_buffer* resp = buffer_create();
            enviar_paquete(sv_plani[1], HANDSHAKE_EXITOSO, resp);
            buffer_destroy(resp);

            t_instruccion instr = { "FREE", "BX", NULL, NULL, NULL };
            int desalojo = syscall_free(&instr, &job, &ctx);

            should_int(desalojo) be equal to(0);

            int op = recibir_operacion(sv_plani[1]);
            should_int(op) be equal to(SYSCALL_FREE);
            t_buffer* sol = recibir_buffer(sv_plani[1]);
            t_buffer_reader* r = buffer_reader_create(sol);
            should_int(buffer_read_int(r)) be equal to(10); // JID
            should_int(buffer_read_int(r)) be equal to(256); // Dir logica
            buffer_reader_destroy(r);
            buffer_destroy(sol);
        } end

        it("syscall_delete_checkpoint desaloja y copia parametro") {
            t_instruccion instr = { "DELETE_CHECKPOINT", "CP_01", NULL, NULL, NULL };
            int desalojo = syscall_delete_checkpoint(&instr, &job, &ctx);

            should_int(desalojo) be equal to(DESALOJO_SYSCALL_DELETE_CHECKPOINT);
            should_string(job.syscall_param) be equal to("CP_01");
        } end
    } end
}
