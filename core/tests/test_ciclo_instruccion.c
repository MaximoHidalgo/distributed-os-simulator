#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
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

context(test_core_ciclo_instruccion) {
    describe("Pruebas del Ciclo de Instruccion (Fetch, Decode, Execute, Interrupciones)") {
        t_contexto_core ctx;
        t_job_actual job;
        t_contexto_ejecucion ctx_ejec;
        int sv_placa[2];
        int sv_plani[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_core));
            ctx.logger = log_create("test_ciclo.log", "TEST_CICLO", false, LOG_LEVEL_DEBUG);

            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_plani);
            ctx.socket_placa = sv_placa[0];
            ctx.socket_planificador = sv_plani[0];

            memset(&job, 0, sizeof(t_job_actual));
            memset(&ctx_ejec, 0, sizeof(t_contexto_ejecucion));
            job.jid = 1;
            job.ctx_ejecucion = &ctx_ejec;
        } end

        after {
            log_destroy(ctx.logger);
            unlink("test_ciclo.log");
            close(sv_placa[0]);
            close(sv_placa[1]);
            close(sv_plani[0]);
            close(sv_plani[1]);
        } end

        it("decode parsea instrucciones con distintas cantidades de parametros") {
            t_instruccion* i1 = decode("NOOP");
            should_string(i1->identificador) be equal to("NOOP");
            should_ptr(i1->parametro1) be null;
            free(i1->identificador); free(i1);

            t_instruccion* i2 = decode("SET AX 123");
            should_string(i2->identificador) be equal to("SET");
            should_string(i2->parametro1) be equal to("AX");
            should_string(i2->parametro2) be equal to("123");
            should_ptr(i2->parametro3) be null;
            free(i2->identificador); free(i2->parametro1); free(i2->parametro2); free(i2);

            t_instruccion* i3 = decode("FORWARD P0 P1 P2 P3");
            should_string(i3->identificador) be equal to("FORWARD");
            should_string(i3->parametro1) be equal to("P0");
            should_string(i3->parametro2) be equal to("P1");
            should_string(i3->parametro3) be equal to("P2");
            should_string(i3->parametro4) be equal to("P3");
            free(i3->identificador); free(i3->parametro1); free(i3->parametro2); free(i3->parametro3); free(i3->parametro4); free(i3);
        } end

        it("execute ejecuta instrucciones validas y reporta desconocidas") {
            t_instruccion* i_valida = decode("SET DX 99");
            int ret = execute(i_valida, &job, &ctx);
            should_int(ret) be equal to(0);
            should_long((long)ctx_ejec.DX) be equal to(99L);
            free(i_valida->identificador); free(i_valida->parametro1); free(i_valida->parametro2); free(i_valida);

            t_instruccion* i_invalida = decode("INSTRUCCION_FANTASMA");
            int ret_err = execute(i_invalida, &job, &ctx);
            should_int(ret_err) be equal to(1); // Desalojo por desconocida
            free(i_invalida->identificador); free(i_invalida);
        } end

        it("chequear_interrupciones retorna 0 si no hay mensajes en socket") {
            int ret = chequear_interrupciones(&ctx, 1);
            should_int(ret) be equal to(0);
        } end

        it("chequear_interrupciones detecta FIN_QUANTUM pendiente") {
            enviar_codigo(sv_plani[1], FIN_QUANTUM);
            int ret = chequear_interrupciones(&ctx, 1);
            should_int(ret) be equal to(FIN_QUANTUM);
        } end

        it("fetch solicita y recibe la instruccion desde Placa") {
            // Simulamos respuesta de Placa
            t_buffer* buf = buffer_create();
            buffer_add_string(buf, "SUM AX BX");
            enviar_paquete(sv_placa[1], LEER_INSTRUCCION, buf);
            buffer_destroy(buf);

            char* texto = fetch(&job, &ctx);
            should_ptr(texto) not be null;
            should_string(texto) be equal to("SUM AX BX");
            free(texto);

            // Consumimos el pedido de fetch
            recibir_operacion(sv_placa[1]);
            t_buffer* b = recibir_buffer(sv_placa[1]);
            buffer_destroy(b);
        } end

        it("fetch retorna NULL ante error de operacion en Placa") {
            enviar_codigo(sv_placa[1], OPERACION_LEER_INSTRUCCION_FALLIDO);

            char* texto = fetch(&job, &ctx);
            should_ptr(texto) be null;

            recibir_operacion(sv_placa[1]);
            t_buffer* b = recibir_buffer(sv_placa[1]);
            buffer_destroy(b);
        } end

        it("chequear_interrupciones detecta desconexion del socket y retorna -1") {
            close(sv_plani[1]);
            int ret = chequear_interrupciones(&ctx, 1);
            should_int(ret) be equal to(-1);
        } end

        it("ejecutar_ciclo_de_instruccion ejecuta secuencia SET y EXIT enviando FIN_PROCESO") {
            // 1ra instruccion para PC=0: SET AX 42
            t_buffer* b_fetch1 = buffer_create();
            buffer_add_string(b_fetch1, "SET AX 42");
            enviar_paquete(sv_placa[1], LEER_INSTRUCCION, b_fetch1);
            buffer_destroy(b_fetch1);

            // 2da instruccion para PC=1: EXIT
            t_buffer* b_fetch2 = buffer_create();
            buffer_add_string(b_fetch2, "EXIT");
            enviar_paquete(sv_placa[1], LEER_INSTRUCCION, b_fetch2);
            buffer_destroy(b_fetch2);

            ejecutar_ciclo_de_instruccion(&job, &ctx);

            // Verificamos que AX quedó en 42
            should_long((long)ctx_ejec.AX) be equal to(42L);

            // Planificador debe recibir FIN_PROCESO
            int op_plan = recibir_operacion(sv_plani[1]);
            should_int(op_plan) be equal to(FIN_PROCESO);
            t_buffer* buf_plan = recibir_buffer(sv_plani[1]);
            t_buffer_reader* r = buffer_reader_create(buf_plan);
            int jid_rec = buffer_read_int(r);
            should_int(jid_rec) be equal to(1);
            t_contexto_ejecucion c_final = buffer_read_contexto(r);
            should_long((long)c_final.AX) be equal to(42L);
            buffer_reader_destroy(r);
            buffer_destroy(buf_plan);

            // Consumimos pedidos de fetch y deslockeo de Placa
            for (int i = 0; i < 2; i++) {
                recibir_operacion(sv_placa[1]); // LEER_INSTRUCCION
                t_buffer* b1 = recibir_buffer(sv_placa[1]);
                buffer_destroy(b1);

                recibir_operacion(sv_placa[1]); // DESLOCKEO_PAGINAS
                t_buffer* b2 = recibir_buffer(sv_placa[1]);
                buffer_destroy(b2);
            }
        } end
    } end
}

