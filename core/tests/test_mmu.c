#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/mmu.h"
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

context(test_core_mmu) {
    describe("Pruebas de la Unidad de Manejo de Memoria (MMU)") {
        t_contexto_core ctx;
        int sv_placa[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_core));
            ctx.logger = log_create("test_mmu.log", "TEST_MMU", false, LOG_LEVEL_DEBUG);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            ctx.socket_placa = sv_placa[0];
            ctx.tam_pagina = 64;
        } end

        after {
            log_destroy(ctx.logger);
            unlink("test_mmu.log");
            close(sv_placa[0]);
            close(sv_placa[1]);
        } end

        it("mmu_traducir calcula direccion fisica correctamente en exito") {
            // dir_logica = 140, con tam_pagina = 64:
            // pagina = 140 / 64 = 2, offset = 140 % 64 = 12
            // Suponemos que placa responde marco 5: dir_fisica = 5 * 64 + 12 = 332

            // Simulamos respuesta de Placa en sv_placa[1]
            t_buffer* buf_resp = buffer_create();
            buffer_add_int(buf_resp, 5); // Marco 5
            enviar_paquete(sv_placa[1], PEDIR_MARCO, buf_resp);
            buffer_destroy(buf_resp);

            uint32_t dir_fisica = 0;
            int ret = mmu_traducir(&ctx, 1, 140, 64, &dir_fisica);

            should_int(ret) be equal to(0);
            should_long((long)dir_fisica) be equal to(332L);

            // Verificamos que la MMU envio PEDIR_MARCO con JID=1 y Pagina=2
            int op_solicitada = recibir_operacion(sv_placa[1]);
            should_int(op_solicitada) be equal to(PEDIR_MARCO);
            t_buffer* buf_sol = recibir_buffer(sv_placa[1]);
            t_buffer_reader* r = buffer_reader_create(buf_sol);
            should_int(buffer_read_int(r)) be equal to(1); // JID
            should_int(buffer_read_int(r)) be equal to(2); // Pagina 2
            buffer_reader_destroy(r);
            buffer_destroy(buf_sol);
        } end

        it("mmu_traducir detecta Page Fault y actualiza pagina_fault en contexto") {
            // Simulamos respuesta PAGE_FAULT desde Placa
            enviar_codigo(sv_placa[1], PAGE_FAULT);

            uint32_t dir_fisica = 0;
            int ret = mmu_traducir(&ctx, 7, 70, 64, &dir_fisica);

            should_int(ret) be equal to(-1);
            should_long((long)ctx.pagina_fault) be equal to(1L); // Pagina 70 / 64 = 1

            // Consumimos el pedido enviado por MMU
            recibir_operacion(sv_placa[1]);
            t_buffer* buf = recibir_buffer(sv_placa[1]);
            buffer_destroy(buf);
        } end

        it("traducir_rango_logico particiona lecturas multi-pagina correctamente") {
            // Queremos leer 100 bytes a partir de dir_logica = 50 con tam_pagina = 64
            // Pagina 0: offset 50 -> 14 bytes (50..63)
            // Pagina 1: offset 0  -> 64 bytes (64..127)
            // Pagina 2: offset 0  -> 22 bytes (128..149) -> Total = 14 + 64 + 22 = 100 bytes

            // Pre-cargamos respuestas de Placa para paginas 0, 1 y 2 con marcos 10, 11 y 12
            for (int marco = 10; marco <= 12; marco++) {
                t_buffer* buf = buffer_create();
                buffer_add_int(buf, marco);
                enviar_paquete(sv_placa[1], PEDIR_MARCO, buf);
                buffer_destroy(buf);
            }

            t_list* fisicas = traducir_rango_logico(&ctx, 1, 50, 100, 64);
            should_ptr(fisicas) not be null;
            should_int(list_size(fisicas)) be equal to(3);

            t_traduccion_fisica* t0 = list_get(fisicas, 0);
            should_long((long)t0->dir_fisica) be equal to((long)(10 * 64 + 50));
            should_long((long)t0->tam_a_leer) be equal to(14L);

            t_traduccion_fisica* t1 = list_get(fisicas, 1);
            should_long((long)t1->dir_fisica) be equal to((long)(11 * 64 + 0));
            should_long((long)t1->tam_a_leer) be equal to(64L);

            t_traduccion_fisica* t2 = list_get(fisicas, 2);
            should_long((long)t2->dir_fisica) be equal to((long)(12 * 64 + 0));
            should_long((long)t2->tam_a_leer) be equal to(22L);

            list_destroy_and_destroy_elements(fisicas, free);

            // Consumimos los 3 pedidos
            for (int i = 0; i < 3; i++) {
                recibir_operacion(sv_placa[1]);
                t_buffer* b = recibir_buffer(sv_placa[1]);
                buffer_destroy(b);
            }
        } end

        it("traducir_rango_logico retorna NULL si alguna pagina produce Page Fault") {
            // Pagina 0 responde marco 3, Pagina 1 responde PAGE_FAULT
            t_buffer* buf = buffer_create();
            buffer_add_int(buf, 3);
            enviar_paquete(sv_placa[1], PEDIR_MARCO, buf);
            buffer_destroy(buf);

            enviar_codigo(sv_placa[1], PAGE_FAULT);

            t_list* fisicas = traducir_rango_logico(&ctx, 1, 0, 128, 64);
            should_ptr(fisicas) be null;

            // Consumimos pedidos
            for (int i = 0; i < 2; i++) {
                recibir_operacion(sv_placa[1]);
                t_buffer* b = recibir_buffer(sv_placa[1]);
                buffer_destroy(b);
            }
        } end

        it("mmu_leer_memoria solicita marcos y lee datos desde Placa correctamente") {
            // Simular respuesta de marco 2 para pagina 0
            t_buffer* buf_marco = buffer_create();
            buffer_add_int(buf_marco, 2);
            enviar_paquete(sv_placa[1], PEDIR_MARCO, buf_marco);
            buffer_destroy(buf_marco);

            // Simular respuesta de LEER_MEMORIA
            uint32_t valor_a_leer = 987654;
            t_buffer* buf_datos = buffer_create();
            buffer_add_int(buf_datos, (int)sizeof(uint32_t));
            buffer_add_stream(buf_datos, &valor_a_leer, sizeof(uint32_t));
            enviar_paquete(sv_placa[1], LEER_MEMORIA, buf_datos);
            buffer_destroy(buf_datos);

            uint32_t valor_leido = 0;
            int ret = mmu_leer_memoria(&ctx, 1, 0, sizeof(uint32_t), &valor_leido);

            should_int(ret) be equal to(0);
            should_long((long)valor_leido) be equal to((long)valor_a_leer);

            // Consumir PEDIR_MARCO
            recibir_operacion(sv_placa[1]);
            t_buffer* b1 = recibir_buffer(sv_placa[1]);
            buffer_destroy(b1);

            // Consumir LEER_MEMORIA
            recibir_operacion(sv_placa[1]);
            t_buffer* b2 = recibir_buffer(sv_placa[1]);
            buffer_destroy(b2);
        } end

        it("mmu_leer_memoria retorna -1 cuando se produce Page Fault") {
            enviar_codigo(sv_placa[1], PAGE_FAULT);

            uint32_t val = 0;
            int ret = mmu_leer_memoria(&ctx, 1, 0, sizeof(uint32_t), &val);

            should_int(ret) be equal to(-1);

            // Consumir PEDIR_MARCO
            recibir_operacion(sv_placa[1]);
            t_buffer* b = recibir_buffer(sv_placa[1]);
            buffer_destroy(b);
        } end

        it("mmu_escribir_memoria solicita marco y envia datos a Placa") {
            t_buffer* buf_marco = buffer_create();
            buffer_add_int(buf_marco, 4);
            enviar_paquete(sv_placa[1], PEDIR_MARCO, buf_marco);
            buffer_destroy(buf_marco);

            // Placa responde ESCRIBIR_MEMORIA OK (int 1)
            t_buffer* buf_resp = buffer_create();
            buffer_add_int(buf_resp, 1);
            enviar_paquete(sv_placa[1], ESCRIBIR_MEMORIA, buf_resp);
            buffer_destroy(buf_resp);

            uint32_t val_escribir = 55555;
            int ret = mmu_escribir_memoria(&ctx, 1, 0, sizeof(uint32_t), &val_escribir);

            should_int(ret) be equal to(0);

            // Consumir PEDIR_MARCO
            recibir_operacion(sv_placa[1]);
            t_buffer* b1 = recibir_buffer(sv_placa[1]);
            buffer_destroy(b1);

            // Consumir ESCRIBIR_MEMORIA enviado por core y validar stream
            int op = recibir_operacion(sv_placa[1]);
            should_int(op) be equal to(ESCRIBIR_MEMORIA);
            t_buffer* b2 = recibir_buffer(sv_placa[1]);
            t_buffer_reader* r = buffer_reader_create(b2);
            should_int(buffer_read_int(r)) be equal to(1); // JID
            should_int(buffer_read_int(r)) be equal to(1); // cant_dfs
            should_int(buffer_read_int(r)) be equal to(4 * 64); // dir_fisica
            should_int(buffer_read_int(r)) be equal to((int)sizeof(uint32_t)); // tam
            void* st = buffer_read_stream(r, sizeof(uint32_t));
            should_int(memcmp(st, &val_escribir, sizeof(uint32_t))) be equal to(0);
            free(st);
            buffer_reader_destroy(r);
            buffer_destroy(b2);
        } end
    } end
}

