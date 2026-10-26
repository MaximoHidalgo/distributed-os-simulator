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
    } end
}
