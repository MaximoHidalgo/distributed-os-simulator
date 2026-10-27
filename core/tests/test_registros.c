#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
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

context(test_core_registros) {
    describe("Pruebas de Manipulación de Registros de CPU") {
        t_contexto_ejecucion ctx;

        before {
            memset(&ctx, 0, sizeof(t_contexto_ejecucion));
        } end

        it("Asignar y leer registros generales AX, BX, CX, DX") {
            asignar_valor_a_registro(&ctx, "AX", 100);
            asignar_valor_a_registro(&ctx, "BX", 200);
            asignar_valor_a_registro(&ctx, "CX", 300);
            asignar_valor_a_registro(&ctx, "DX", 400);

            should_long((long)leer_registro(&ctx, "AX")) be equal to(100L);
            should_long((long)leer_registro(&ctx, "BX")) be equal to(200L);
            should_long((long)leer_registro(&ctx, "CX")) be equal to(300L);
            should_long((long)leer_registro(&ctx, "DX")) be equal to(400L);
        } end

        it("Asignar y leer registros especiales PC, P0-P5, E1-E3") {
            asignar_valor_a_registro(&ctx, "PC", 10);
            asignar_valor_a_registro(&ctx, "P0", 50);
            asignar_valor_a_registro(&ctx, "P1", 51);
            asignar_valor_a_registro(&ctx, "P2", 52);
            asignar_valor_a_registro(&ctx, "P3", 53);
            asignar_valor_a_registro(&ctx, "P4", 54);
            asignar_valor_a_registro(&ctx, "P5", 55);
            asignar_valor_a_registro(&ctx, "E1", 71);
            asignar_valor_a_registro(&ctx, "E2", 72);
            asignar_valor_a_registro(&ctx, "E3", 73);

            should_long((long)leer_registro(&ctx, "PC")) be equal to(10L);
            should_long((long)leer_registro(&ctx, "P0")) be equal to(50L);
            should_long((long)leer_registro(&ctx, "P5")) be equal to(55L);
            should_long((long)leer_registro(&ctx, "E1")) be equal to(71L);
            should_long((long)leer_registro(&ctx, "E3")) be equal to(73L);
        } end

        it("Valores límites en registros (0 y UINT32_MAX)") {
            asignar_valor_a_registro(&ctx, "AX", 0xFFFFFFFFU);
            should_long((long)leer_registro(&ctx, "AX")) be equal to((long)0xFFFFFFFFU);

            asignar_valor_a_registro(&ctx, "AX", 0);
            should_long((long)leer_registro(&ctx, "AX")) be equal to(0L);
        } end

        it("Registro inválido retorna 0 y no falla") {
            asignar_valor_a_registro(&ctx, "REG_FANTASMA", 999);
            uint32_t val = leer_registro(&ctx, "REG_FANTASMA");
            should_long((long)val) be equal to(0L);
        } end

        it("es_registro valida nombres conocidos y rechaza constantes") {
            should_bool(es_registro("AX")) be truthy;
            should_bool(es_registro("BX")) be truthy;
            should_bool(es_registro("CX")) be truthy;
            should_bool(es_registro("DX")) be truthy;
            should_bool(es_registro("PC")) be truthy;
            should_bool(es_registro("P0")) be truthy;
            should_bool(es_registro("E1")) be truthy;

            should_bool(es_registro("123")) be falsey;
            should_bool(es_registro("EAX")) be falsey;
            should_bool(es_registro("INVALID")) be falsey;
            should_bool(es_registro(NULL)) be falsey;
        } end

        it("obtener_tamanio_registro retorna 4 para registros validos y 0 para invalidos") {
            should_int(obtener_tamanio_registro("AX")) be equal to(4);
            should_int(obtener_tamanio_registro("PC")) be equal to(4);
            should_int(obtener_tamanio_registro("INVALIDO")) be equal to(0);
        } end

        it("obtener_valor_parametro resuelve registros e inmediatos numericos") {
            ctx.AX = 88;
            should_long((long)obtener_valor_parametro(&ctx, "AX")) be equal to(88L);
            should_long((long)obtener_valor_parametro(&ctx, "500")) be equal to(500L);
            should_long((long)obtener_valor_parametro(&ctx, "0")) be equal to(0L);
            should_long((long)obtener_valor_parametro(&ctx, NULL)) be equal to(0L);
        } end

        it("Manipulacion de registros es insensible a mayusculas y minusculas") {
            asignar_valor_a_registro(&ctx, "ax", 1234);
            asignar_valor_a_registro(&ctx, "pc", 77);

            should_long((long)leer_registro(&ctx, "AX")) be equal to(1234L);
            should_long((long)leer_registro(&ctx, "Ax")) be equal to(1234L);
            should_long((long)leer_registro(&ctx, "PC")) be equal to(77L);
            should_long((long)leer_registro(&ctx, "Pc")) be equal to(77L);
            should_bool(es_registro("dx")) be truthy;
            should_bool(es_registro("e2")) be truthy;
        } end

        it("Sobreescritura secuencial actualiza el valor del registro correctamente") {
            asignar_valor_a_registro(&ctx, "BX", 10);
            should_long((long)leer_registro(&ctx, "BX")) be equal to(10L);

            asignar_valor_a_registro(&ctx, "BX", 20);
            should_long((long)leer_registro(&ctx, "BX")) be equal to(20L);

            asignar_valor_a_registro(&ctx, "BX", 0);
            should_long((long)leer_registro(&ctx, "BX")) be equal to(0L);
        } end
    } end
}

