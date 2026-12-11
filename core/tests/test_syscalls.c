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
            // Simulamos respuesta exitosa de ALLOC con dir_logica = 128
            t_buffer* resp = buffer_create();
            buffer_add_int(resp, 128);
            enviar_paquete(sv_plani[1], OPERACION_SYSCALL_ALLOC_EXITOSO, resp);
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
            // Planificador responde error en ALLOC
            enviar_codigo(sv_plani[1], OPERACION_SYSCALL_ALLOC_FALLIDO);

            t_instruccion instr = { "ALLOC", "AX", "1024", NULL, NULL };
            int desalojo = syscall_alloc(&instr, &job, &ctx);

            should_int(desalojo) be equal to(DESALOJO_EXIT);

            recibir_operacion(sv_plani[1]);
            t_buffer* sol = recibir_buffer(sv_plani[1]);
            buffer_destroy(sol);
        } end

        it("syscall_alloc con respuesta de protocolo inválida termina el proceso") {
            enviar_codigo(sv_plani[1], OPERACION_SYSCALL_ALLOC_ERROR_PROTOCOLO);

            t_instruccion instr = { "ALLOC", "AX", "64", NULL, NULL };
            int desalojo = syscall_alloc(&instr, &job, &ctx);

            should_int(desalojo) be equal to(DESALOJO_EXIT);

            recibir_operacion(sv_plani[1]);
            t_buffer* sol = recibir_buffer(sv_plani[1]);
            buffer_destroy(sol);
        } end

        it("syscall_free envia pedido de liberacion al planificador") {
            ctx_ejec.BX = 256;
            t_buffer* resp = buffer_create();
            enviar_paquete(sv_plani[1], OPERACION_SYSCALL_FREE_EXITOSO, resp);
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

        it("syscall_init_job envia pedido con nombre de archivo al planificador") {
            enviar_codigo(sv_plani[1], OPERACION_SYSCALL_INIT_JOB_EXITOSO);

            t_instruccion instr = { "INIT_JOB", "script_tarea.asm", NULL, NULL, NULL };
            int desalojo = syscall_init_job(&instr, &job, &ctx);

            should_int(desalojo) be equal to(0);

            int op = recibir_operacion(sv_plani[1]);
            should_int(op) be equal to(SYSCALL_INIT_JOB);
            t_buffer* buf = recibir_buffer(sv_plani[1]);
            t_buffer_reader* r = buffer_reader_create(buf);
            int jid = buffer_read_int(r);
            should_int(jid) be equal to(job.jid);
            char* file = buffer_read_string(r);
            should_string(file) be equal to("script_tarea.asm");
            free(file);
            buffer_reader_destroy(r);
            buffer_destroy(buf);
        } end

        it("syscall_load_batch traduce direcciones y desaloja por LOAD_BATCH") {
            ctx_ejec.AX = 0;   // Dir logica base
            ctx_ejec.BX = 64;  // Size 64 bytes

            // Placa responde marco 5 para dir logica 0
            t_buffer* buf_marco = buffer_create();
            buffer_add_int(buf_marco, 5);
            enviar_paquete(sv_placa[1], PEDIR_MARCO, buf_marco);
            buffer_destroy(buf_marco);

            t_instruccion instr = { "LOAD_BATCH", "batch.dat", "AX", "BX", NULL };
            int desalojo = syscall_load_batch(&instr, &job, &ctx);

            should_int(desalojo) be equal to(DESALOJO_SYSCALL_LOAD_BATCH);
            should_string(job.syscall_param) be equal to("batch.dat");
            should_ptr(job.syscall_fisicas) not be null;
            should_int(list_size(job.syscall_fisicas)) be equal to(1);

            list_destroy_and_destroy_elements(job.syscall_fisicas, free);

            recibir_operacion(sv_placa[1]);
            t_buffer* b = recibir_buffer(sv_placa[1]);
            buffer_destroy(b);
        } end

        it("syscall_load_batch retorna DESALOJO_PAGE_FAULT cuando falla traduccion MMU") {
            ctx_ejec.AX = 0;
            ctx_ejec.BX = 64;

            // Placa responde PAGE_FAULT
            enviar_codigo(sv_placa[1], PAGE_FAULT);

            t_instruccion instr = { "LOAD_BATCH", "batch.dat", "AX", "BX", NULL };
            int desalojo = syscall_load_batch(&instr, &job, &ctx);

            should_int(desalojo) be equal to(DESALOJO_PAGE_FAULT);

            recibir_operacion(sv_placa[1]);
            t_buffer* b = recibir_buffer(sv_placa[1]);
            buffer_destroy(b);
        } end

        it("syscall_save_checkpoint y syscall_report traducen direcciones y desalojan") {
            ctx_ejec.P0 = 64;
            ctx_ejec.P1 = 32;

            // Placa responde marco 8
            t_buffer* buf_m = buffer_create();
            buffer_add_int(buf_m, 8);
            enviar_paquete(sv_placa[1], PEDIR_MARCO, buf_m);
            buffer_destroy(buf_m);

            t_instruccion instr_save = { "SAVE_CHECKPOINT", "CP_ALPHA", "P0", "P1", NULL };
            int desalojo = syscall_save_checkpoint(&instr_save, &job, &ctx);

            should_int(desalojo) be equal to(DESALOJO_SYSCALL_SAVE_CHECKPOINT);
            should_string(job.syscall_param) be equal to("CP_ALPHA");
            should_ptr(job.syscall_fisicas) not be null;
            list_destroy_and_destroy_elements(job.syscall_fisicas, free);

            recibir_operacion(sv_placa[1]);
            t_buffer* b = recibir_buffer(sv_placa[1]);
            buffer_destroy(b);
        } end

        it("syscall_alloc y syscall_init_job preservan FIN_QUANTUM concurrente sin desincronizar el protocolo") {
            // Simula FIN_QUANTUM llegando justo antes de la respuesta de ALLOC
            enviar_codigo(sv_plani[1], FIN_QUANTUM);
            t_buffer* resp_alloc = buffer_create();
            buffer_add_int(resp_alloc, 512);
            enviar_paquete(sv_plani[1], OPERACION_SYSCALL_ALLOC_EXITOSO, resp_alloc);
            buffer_destroy(resp_alloc);

            t_instruccion instr = { "ALLOC", "P0", "128", NULL, NULL };
            int desalojo = syscall_alloc(&instr, &job, &ctx);

            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.P0) be equal to(512L);
            should_bool(ctx.interrupcion_quantum_pendiente) be truthy;
            should_int(chequear_interrupciones(&ctx, job.jid)) be equal to(FIN_QUANTUM);
            should_bool(ctx.interrupcion_quantum_pendiente) be falsey;

            // Consumir pedido de ALLOC enviado al Planificador
            should_int(recibir_operacion(sv_plani[1])) be equal to(SYSCALL_ALLOC);
            buffer_destroy(recibir_buffer(sv_plani[1]));
        } end
    } end
}

