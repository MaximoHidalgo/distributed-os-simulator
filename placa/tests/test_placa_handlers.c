#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/placa_handlers.h"
#include "../src/placa_paginacion.h"
#include "../src/placa_offload.h"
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

context(test_placa_handlers) {
    describe("Pruebas de Handlers de Peticiones en Placa") {
        t_contexto_placa ctx;
        int sv_core[2];
        int sv_plani[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_placa));
            ctx.logger = log_create("test_phandlers.log", "TEST_PHANDLERS", false, LOG_LEVEL_DEBUG);
            ctx.tam_memoria = 512;
            ctx.tam_pagina = 64;
            ctx.tam_offload = 2048;
            ctx.path_offload = "/tmp/test_phandlers_offload.bin";
            ctx.algoritmo_reemplazo = "CLOCK-M";
            ctx.retardo_memoria = 0;
            ctx.retardo_offload = 0;

            inicializar_archivo_offload(&ctx);
            inicializar_paginacion(&ctx);
            ctx.instrucciones_por_pid = dictionary_create();

            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_core);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_plani);
        } end

        after {
            limpiar_paginacion(&ctx);
            limpiar_archivo_offload(&ctx);
            dictionary_destroy(ctx.instrucciones_por_pid);
            unlink("/tmp/test_phandlers_offload.bin");
            log_destroy(ctx.logger);
            unlink("test_phandlers.log");
            close(sv_core[0]);
            close(sv_core[1]);
            close(sv_plani[0]);
            close(sv_plani[1]);
        } end

        it("procesar_pedir_tam_pagina responde el tamaño de pagina de configuracion") {
            // El core envia PEDIR_TAM_PAGINA con buffer vacio
            t_buffer* buf = buffer_create();
            enviar_paquete(sv_core[0], PEDIR_TAM_PAGINA, buf);
            buffer_destroy(buf);

            recibir_operacion(sv_core[1]);
            procesar_pedir_tam_pagina(&ctx, sv_core[1]);

            int op = recibir_operacion(sv_core[0]);
            should_int(op) be equal to(PEDIR_TAM_PAGINA);

            t_buffer* resp = recibir_buffer(sv_core[0]);
            t_buffer_reader* r = buffer_reader_create(resp);
            int tam_recibido = buffer_read_int(r);
            should_int(tam_recibido) be equal to(64);

            buffer_reader_destroy(r);
            buffer_destroy(resp);
        } end

        it("procesar_asignar_espacio y procesar_liberar_espacio gestionan memoria dinámicamente") {
            crear_job_en_memoria(&ctx, 10);

            // Planificador envia ASIGNAR_ESPACIO (PID=10, tamanio=64)
            t_buffer* b_asig = buffer_create();
            buffer_add_int(b_asig, 10);
            buffer_add_int(b_asig, 64);
            enviar_paquete(sv_plani[0], ASIGNAR_ESPACIO, b_asig);
            buffer_destroy(b_asig);

            recibir_operacion(sv_plani[1]);
            procesar_asignar_espacio(&ctx, sv_plani[1]);

            // procesar_asignar_espacio envia primero HANDSHAKE_EXITOSO y luego paquete ASIGNAR_ESPACIO
            int cod_hs = recibir_operacion(sv_plani[0]);
            should_int(cod_hs) be equal to(HANDSHAKE_EXITOSO);

            int op_asig = recibir_operacion(sv_plani[0]);
            should_int(op_asig) be equal to(ASIGNAR_ESPACIO);

            t_buffer* resp_asig = recibir_buffer(sv_plani[0]);
            t_buffer_reader* r_asig = buffer_reader_create(resp_asig);
            int dir_logica = buffer_read_int(r_asig);
            should_int(dir_logica) be equal to(0);
            buffer_reader_destroy(r_asig);
            buffer_destroy(resp_asig);

            // Ahora liberamos el espacio
            t_buffer* b_lib = buffer_create();
            buffer_add_int(b_lib, 10);
            buffer_add_int(b_lib, dir_logica);
            enviar_paquete(sv_plani[0], LIBERAR_ESPACIO, b_lib);
            buffer_destroy(b_lib);

            recibir_operacion(sv_plani[1]);
            procesar_liberar_espacio(&ctx, sv_plani[1]);

            // procesar_liberar_espacio envia HANDSHAKE_EXITOSO como confirmacion
            int op_lib = recibir_operacion(sv_plani[0]);
            should_int(op_lib) be equal to(HANDSHAKE_EXITOSO);
        } end

        it("procesar_escribir_memoria y procesar_leer_memoria leen y escriben en RAM") {
            crear_job_en_memoria(&ctx, 20);
            asignar_espacio(&ctx, 20, 64);
            resolver_page_fault(&ctx, 20, 0); // Marco 0

            // Escribir 4 bytes "HOLA" en direccion fisica 0
            t_buffer* b_esc = buffer_create();
            buffer_add_int(b_esc, 20); // JID
            buffer_add_int(b_esc, 1);  // cant fisicas = 1
            buffer_add_int(b_esc, 0);  // dir fisica 0
            buffer_add_int(b_esc, 4);  // tam a escribir 4
            buffer_add_stream(b_esc, "HOLA", 4);
            enviar_paquete(sv_core[0], ESCRIBIR_MEMORIA, b_esc);
            buffer_destroy(b_esc);

            recibir_operacion(sv_core[1]);
            procesar_escribir_memoria(&ctx, sv_core[1], 1);

            int op_esc = recibir_operacion(sv_core[0]);
            should_int(op_esc) be equal to(ESCRIBIR_MEMORIA);
            t_buffer* resp_esc = recibir_buffer(sv_core[0]);
            buffer_destroy(resp_esc);

            // Ahora leer los 4 bytes de direccion fisica 0
            t_buffer* b_lec = buffer_create();
            buffer_add_int(b_lec, 20);
            buffer_add_int(b_lec, 1);
            buffer_add_int(b_lec, 0);
            buffer_add_int(b_lec, 4);
            enviar_paquete(sv_core[0], LEER_MEMORIA, b_lec);
            buffer_destroy(b_lec);

            recibir_operacion(sv_core[1]);
            procesar_leer_memoria(&ctx, sv_core[1], 1);

            int op_lec = recibir_operacion(sv_core[0]);
            should_int(op_lec) be equal to(LEER_MEMORIA);

            t_buffer* resp_lec = recibir_buffer(sv_core[0]);
            t_buffer_reader* r_lec = buffer_reader_create(resp_lec);
            int tam_leido = buffer_read_int(r_lec);
            should_int(tam_leido) be equal to(4);
            char* datos = buffer_read_stream(r_lec, 4);
            should_int(memcmp(datos, "HOLA", 4)) be equal to(0);

            free(datos);
            buffer_reader_destroy(r_lec);
            buffer_destroy(resp_lec);
        } end
    } end
}
