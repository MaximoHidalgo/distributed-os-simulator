#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/placa_paginacion.h"
#include "../src/placa_offload.h"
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

context(test_placa_paginacion) {
    describe("Pruebas del Subsistema de Paginacion y Marcos") {
        t_contexto_placa ctx;

        before {
            memset(&ctx, 0, sizeof(t_contexto_placa));
            ctx.logger = log_create("test_pag.log", "TEST_PAG", false, LOG_LEVEL_DEBUG);
            ctx.tam_memoria = 256;      // 4 frames
            ctx.tam_pagina = 64;
            ctx.tam_offload = 1024;     // 16 bloques
            ctx.path_offload = "/tmp/test_pag_offload.bin";
            ctx.algoritmo_reemplazo = "CLOCK-M";

            inicializar_archivo_offload(&ctx);
            inicializar_paginacion(&ctx);
            ctx.instrucciones_por_pid = dictionary_create();
        } end

        after {
            limpiar_paginacion(&ctx);
            limpiar_archivo_offload(&ctx);
            dictionary_destroy(ctx.instrucciones_por_pid);
            unlink("/tmp/test_pag_offload.bin");
            log_destroy(ctx.logger);
            unlink("test_pag.log");
        } end

        it("crear_job_en_memoria inicializa las estructuras del proceso") {
            crear_job_en_memoria(&ctx, 1);
            char* pid_str = string_itoa(1);
            t_tabla_pagina* tp = dictionary_get(ctx.tablas_paginas, pid_str);
            free(pid_str);

            should_ptr(tp) not be null;
            should_int(list_size(tp->paginas)) be equal to(0);
        } end

        it("asignar_espacio reserva paginas contiguas en offload y retorna direccion logica") {
            crear_job_en_memoria(&ctx, 2);

            // Reservamos 128 bytes -> 2 paginas (64 bytes c/u)
            int dir_logica = asignar_espacio(&ctx, 2, 128);
            should_int(dir_logica) be equal to(0);

            char* pid_str = string_itoa(2);
            t_tabla_pagina* tp = dictionary_get(ctx.tablas_paginas, pid_str);
            free(pid_str);

            should_int(list_size(tp->paginas)) be equal to(2);

            t_pagina* p0 = list_get(tp->paginas, 0);
            t_pagina* p1 = list_get(tp->paginas, 1);
            should_bool(p0->presente) be falsey;
            should_bool(p1->presente) be falsey;
            should_int(p0->nro_pagina) be equal to(0);
            should_int(p1->nro_pagina) be equal to(1);

            // Siguiente asignacion de 64 bytes -> dir_logica 128
            int dir2 = asignar_espacio(&ctx, 2, 64);
            should_int(dir2) be equal to(128);
            should_int(list_size(tp->paginas)) be equal to(3);
        } end

        it("obtener_marco_de_pagina retorna -1 en Page Fault y marco asignado al resolver") {
            crear_job_en_memoria(&ctx, 3);
            asignar_espacio(&ctx, 3, 64);

            int marco_inicial = obtener_marco_de_pagina(&ctx, 3, 0);
            should_int(marco_inicial) be equal to(-1); // Page fault

            resolver_page_fault(&ctx, 3, 0);

            int marco_cargado = obtener_marco_de_pagina(&ctx, 3, 0);
            should_int(marco_cargado) be equal to(0); // Primer marco libre
        } end

        it("deslockear_paginas limpia el bit de lockeo de todas las paginas del job") {
            crear_job_en_memoria(&ctx, 4);
            asignar_espacio(&ctx, 4, 128);

            char* pid_str = string_itoa(4);
            t_tabla_pagina* tp = dictionary_get(ctx.tablas_paginas, pid_str);
            free(pid_str);

            t_pagina* p0 = list_get(tp->paginas, 0);
            p0->lockeado = true;

            deslockear_paginas(&ctx, 4);
            should_bool(p0->lockeado) be falsey;
        } end

        it("finalizar_job_en_memoria libera marcos y estructuras del job") {
            crear_job_en_memoria(&ctx, 5);
            asignar_espacio(&ctx, 5, 64);
            resolver_page_fault(&ctx, 5, 0);

            // Verificamos que el frame 0 está ocupado
            should_bool(bitarray_test_bit(ctx.frames_libres, 0)) be truthy;

            finalizar_job_en_memoria(&ctx, 5);

            // Verificamos que el frame 0 se libero
            should_bool(bitarray_test_bit(ctx.frames_libres, 0)) be falsey;

            char* pid_str = string_itoa(5);
            should_bool(dictionary_has_key(ctx.tablas_paginas, pid_str)) be falsey;
            free(pid_str);
        } end
    } end
}
