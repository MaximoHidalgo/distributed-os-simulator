#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "../src/instrucciones.h"
#include "../src/registros.h"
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

context(test_core_instrucciones) {
    describe("Pruebas de Conjunto de Instrucciones del Core") {
        t_contexto_core ctx_core;
        t_job_actual job;
        t_contexto_ejecucion ctx_ejec;

        before {
            memset(&ctx_core, 0, sizeof(t_contexto_core));
            ctx_core.logger = log_create("test_core.log", "TEST_CORE", false, LOG_LEVEL_DEBUG);

            memset(&job, 0, sizeof(t_job_actual));
            memset(&ctx_ejec, 0, sizeof(t_contexto_ejecucion));
            job.jid = 1;
            job.ctx_ejecucion = &ctx_ejec;
        } end

        after {
            log_destroy(ctx_core.logger);
            unlink("test_core.log");
        } end

        it("instruction_get_by_name encuentra instrucciones sin importar mayusculas") {
            should_ptr(instruction_get_by_name("SET")) not be null;
            should_ptr(instruction_get_by_name("set")) not be null;
            should_ptr(instruction_get_by_name("sum")) not be null;
            should_ptr(instruction_get_by_name("SUB")) not be null;
            should_ptr(instruction_get_by_name("JNZ")) not be null;
            should_ptr(instruction_get_by_name("NOOP")) not be null;
            should_ptr(instruction_get_by_name("EXIT")) not be null;
            should_ptr(instruction_get_by_name("INEXISTENTE")) be null;
        } end

        it("Instruccion SET asigna constantes y valores entre registros") {
            t_instruccion instr1 = { "SET", "AX", "123", NULL, NULL };
            int desalojo = instr_set(&instr1, &job, &ctx_core);
            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.AX) be equal to(123L);

            t_instruccion instr2 = { "SET", "BX", "AX", NULL, NULL };
            desalojo = instr_set(&instr2, &job, &ctx_core);
            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.BX) be equal to(123L);
        } end

        it("Instruccion SUM suma constantes y registros") {
            ctx_ejec.AX = 50;
            t_instruccion instr1 = { "SUM", "AX", "25", NULL, NULL };
            int desalojo = instr_sum(&instr1, &job, &ctx_core);
            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.AX) be equal to(75L);

            ctx_ejec.BX = 15;
            t_instruccion instr2 = { "SUM", "AX", "BX", NULL, NULL };
            desalojo = instr_sum(&instr2, &job, &ctx_core);
            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.AX) be equal to(90L);
        } end

        it("Instruccion SUB resta constantes y registros") {
            ctx_ejec.AX = 100;
            t_instruccion instr1 = { "SUB", "AX", "30", NULL, NULL };
            int desalojo = instr_sub(&instr1, &job, &ctx_core);
            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.AX) be equal to(70L);

            ctx_ejec.DX = 20;
            t_instruccion instr2 = { "SUB", "AX", "DX", NULL, NULL };
            desalojo = instr_sub(&instr2, &job, &ctx_core);
            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.AX) be equal to(50L);
        } end

        it("Instruccion JNZ salta si registro != 0") {
            ctx_ejec.AX = 1;
            ctx_ejec.PC = 5;
            t_instruccion instr = { "JNZ", "AX", "20", NULL, NULL };
            int desalojo = instr_jnz(&instr, &job, &ctx_core);
            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.PC) be equal to(20L);
        } end

        it("Instruccion JNZ no salta si registro == 0") {
            ctx_ejec.AX = 0;
            ctx_ejec.PC = 5;
            t_instruccion instr = { "JNZ", "AX", "20", NULL, NULL };
            int desalojo = instr_jnz(&instr, &job, &ctx_core);
            should_int(desalojo) be equal to(0);
            should_long((long)ctx_ejec.PC) be equal to(5L);
        } end

        it("Instruccion NOOP retorna 0 y permite repeticiones") {
            t_instruccion instr1 = { "NOOP", NULL, NULL, NULL, NULL };
            int desalojo = instr_noop(&instr1, &job, &ctx_core);
            should_int(desalojo) be equal to(0);

            t_instruccion instr2 = { "NOOP", "3", NULL, NULL, NULL };
            desalojo = instr_noop(&instr2, &job, &ctx_core);
            should_int(desalojo) be equal to(0);
        } end

        it("Instruccion EXIT retorna señal de desalojo 1") {
            t_instruccion instr = { "EXIT", NULL, NULL, NULL, NULL };
            int desalojo = instr_exit(&instr, &job, &ctx_core);
            should_int(desalojo) be equal to(1);
        } end

        it("Instruccion SUM y SUB manejan overflow y underflow aritmetico de 32 bits") {
            ctx_ejec.AX = 0xFFFFFFFFU;
            t_instruccion sum_overflow = { "SUM", "AX", "1", NULL, NULL };
            instr_sum(&sum_overflow, &job, &ctx_core);
            should_long((long)ctx_ejec.AX) be equal to(0L);

            t_instruccion sub_underflow = { "SUB", "AX", "1", NULL, NULL };
            instr_sub(&sub_underflow, &job, &ctx_core);
            should_long((long)ctx_ejec.AX) be equal to((long)0xFFFFFFFFU);
        } end

        it("Instruccion JNZ soporta registros como destino de salto") {
            ctx_ejec.AX = 1;
            ctx_ejec.BX = 88;
            ctx_ejec.PC = 0;

            t_instruccion jnz_reg = { "JNZ", "AX", "BX", NULL, NULL };
            instr_jnz(&jnz_reg, &job, &ctx_core);
            should_long((long)ctx_ejec.PC) be equal to(88L);
        } end

        it("Instruccion FORWARD ejecuta operacion neuronal y actualiza E1, E2, E3") {
            int sv_placa[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            ctx_core.socket_placa = sv_placa[0];
            ctx_core.tam_pagina = 64;

            // Parametros: FORWARD P0 P1 P2 P3
            // P0: dir pesos (0), P1: dir entradas (64), P2: dir salida (128), P3: acumulador inicial (10)
            ctx_ejec.P0 = 0;
            ctx_ejec.P1 = 64;
            ctx_ejec.P2 = 128;
            ctx_ejec.P3 = 10;

            // 1. Simular lectura pesos: PEDIR_MARCO (marco 1) y LEER_MEMORIA (valor 3)
            t_buffer* b1 = buffer_create(); buffer_add_int(b1, 1);
            enviar_paquete(sv_placa[1], PEDIR_MARCO, b1); buffer_destroy(b1);
            uint32_t val_peso = 3;
            t_buffer* b2 = buffer_create(); buffer_add_int(b2, sizeof(uint32_t)); buffer_add_stream(b2, &val_peso, sizeof(uint32_t));
            enviar_paquete(sv_placa[1], LEER_MEMORIA, b2); buffer_destroy(b2);

            // 2. Simular lectura entradas: PEDIR_MARCO (marco 2) y LEER_MEMORIA (valor 4)
            t_buffer* b3 = buffer_create(); buffer_add_int(b3, 2);
            enviar_paquete(sv_placa[1], PEDIR_MARCO, b3); buffer_destroy(b3);
            uint32_t val_entrada = 4;
            t_buffer* b4 = buffer_create(); buffer_add_int(b4, sizeof(uint32_t)); buffer_add_stream(b4, &val_entrada, sizeof(uint32_t));
            enviar_paquete(sv_placa[1], LEER_MEMORIA, b4); buffer_destroy(b4);

            // 3. Simular escritura salida: PEDIR_MARCO (marco 3) y ESCRIBIR_MEMORIA (ok 1)
            t_buffer* b5 = buffer_create(); buffer_add_int(b5, 3);
            enviar_paquete(sv_placa[1], PEDIR_MARCO, b5); buffer_destroy(b5);
            t_buffer* b6 = buffer_create(); buffer_add_int(b6, 1);
            enviar_paquete(sv_placa[1], ESCRIBIR_MEMORIA, b6); buffer_destroy(b6);

            t_instruccion fwd = { "FORWARD", "P0", "P1", "P2", "P3" };
            int ret = instr_forward(&fwd, &job, &ctx_core);

            should_int(ret) be equal to(0);
            // Acumulador = 10 + (3 * 4) = 22
            should_long((long)ctx_ejec.E1) be equal to(3L);
            should_long((long)ctx_ejec.E2) be equal to(4L);
            should_long((long)ctx_ejec.E3) be equal to(22L);
            should_long((long)ctx_ejec.P3) be equal to(22L);

            // Limpiar buffers pendientes consumiendo del socket
            for (int i = 0; i < 3; i++) {
                recibir_operacion(sv_placa[1]);
                t_buffer* b = recibir_buffer(sv_placa[1]);
                buffer_destroy(b);
            }

            close(sv_placa[0]);
            close(sv_placa[1]);
        } end

        it("Instruccion FORWARD propaga Page Fault cuando falla la lectura de pesos") {
            int sv_placa[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            ctx_core.socket_placa = sv_placa[0];
            ctx_core.tam_pagina = 64;

            ctx_ejec.P0 = 0;
            ctx_ejec.P1 = 64;
            ctx_ejec.P2 = 128;
            ctx_ejec.P3 = 0;

            // Placa responde PAGE_FAULT
            enviar_codigo(sv_placa[1], PAGE_FAULT);

            t_instruccion fwd = { "FORWARD", "P0", "P1", "P2", "P3" };
            int ret = instr_forward(&fwd, &job, &ctx_core);

            should_int(ret) be equal to(-1);

            recibir_operacion(sv_placa[1]);
            t_buffer* b = recibir_buffer(sv_placa[1]);
            buffer_destroy(b);

            close(sv_placa[0]);
            close(sv_placa[1]);
        } end
    } end
}

