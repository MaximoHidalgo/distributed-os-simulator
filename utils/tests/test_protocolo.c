#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <utils/protocolo/protocolo.h>
#include <utils/dominio/estructuras_comunes.h>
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

context(test_utils_protocolo) {
    describe("Pruebas de Protocolo y Serialización de Buffers") {

        it("buffer_create inicializa un buffer vacío con size 0") {
            t_buffer* buf = buffer_create();
            should_ptr(buf) not be null;
            should_int(buf->size) be equal to(0);
            should_ptr(buf->stream) be null;
            buffer_destroy(buf);
        } end

        it("Serialización y lectura de enteros (int y uint32)") {
            t_buffer* buf = buffer_create();
            buffer_add_int(buf, 42);
            buffer_add_int(buf, -12345);
            buffer_add_int(buf, 0);
            buffer_add_uint32(buf, 3000000000U);
            buffer_add_uint32(buf, 0U);

            should_int(buf->size) be equal to((int)(sizeof(int) * 3 + sizeof(uint32_t) * 2));

            t_buffer_reader* reader = buffer_reader_create(buf);
            should_ptr(reader) not be null;
            should_int(reader->offset) be equal to(0);

            should_int(buffer_read_int(reader)) be equal to(42);
            should_int(buffer_read_int(reader)) be equal to(-12345);
            should_int(buffer_read_int(reader)) be equal to(0);
            should_long((long)buffer_read_uint32(reader)) be equal to((long)3000000000U);
            should_long((long)buffer_read_uint32(reader)) be equal to(0L);

            should_int(reader->offset) be equal to(buf->size);

            buffer_reader_destroy(reader);
            buffer_destroy(buf);
        } end

        it("Serialización y lectura de strings comunes y cadenas vacías") {
            t_buffer* buf = buffer_create();
            buffer_add_string(buf, "HOLA_MUNDO");
            buffer_add_string(buf, "");
            buffer_add_string(buf, "Texto con espacios y símbolos: 123!@#");

            t_buffer_reader* reader = buffer_reader_create(buf);

            char* str1 = buffer_read_string(reader);
            should_string(str1) be equal to("HOLA_MUNDO");
            free(str1);

            char* str2 = buffer_read_string(reader);
            should_string(str2) be equal to("");
            free(str2);

            char* str3 = buffer_read_string(reader);
            should_string(str3) be equal to("Texto con espacios y símbolos: 123!@#");
            free(str3);

            buffer_reader_destroy(reader);
            buffer_destroy(buf);
        } end

        it("Serialización y lectura de stream binario arbitrario") {
            t_buffer* buf = buffer_create();
            uint8_t datos_raw[8] = { 0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x02, 0x03, 0x04 };
            buffer_add_stream(buf, datos_raw, 8);

            t_buffer_reader* reader = buffer_reader_create(buf);
            void* leido = buffer_read_stream(reader, 8);
            should_ptr(leido) not be null;

            int cmp = memcmp(datos_raw, leido, 8);
            should_int(cmp) be equal to(0);

            free(leido);
            buffer_reader_destroy(reader);
            buffer_destroy(buf);
        } end

        it("Serialización y lectura de contexto de ejecución completo") {
            t_contexto_ejecucion ctx_orig;
            memset(&ctx_orig, 0, sizeof(t_contexto_ejecucion));
            ctx_orig.PC = 42;
            ctx_orig.P0 = 1;
            ctx_orig.P1 = 2;
            ctx_orig.P2 = 3;
            ctx_orig.P3 = 4;
            ctx_orig.P4 = 5;
            ctx_orig.P5 = 6;
            ctx_orig.AX = 10;
            ctx_orig.BX = 20;
            ctx_orig.CX = 30;
            ctx_orig.DX = 40;
            ctx_orig.E1 = 100;
            ctx_orig.E2 = 200;
            ctx_orig.E3 = 300;

            t_buffer* buf = buffer_create();
            buffer_add_contexto(buf, &ctx_orig);

            t_buffer_reader* reader = buffer_reader_create(buf);
            t_contexto_ejecucion ctx_dest = buffer_read_contexto(reader);

            should_long((long)ctx_dest.PC) be equal to(42L);
            should_long((long)ctx_dest.P0) be equal to(1L);
            should_long((long)ctx_dest.P1) be equal to(2L);
            should_long((long)ctx_dest.P2) be equal to(3L);
            should_long((long)ctx_dest.P3) be equal to(4L);
            should_long((long)ctx_dest.P4) be equal to(5L);
            should_long((long)ctx_dest.P5) be equal to(6L);
            should_long((long)ctx_dest.AX) be equal to(10L);
            should_long((long)ctx_dest.BX) be equal to(20L);
            should_long((long)ctx_dest.CX) be equal to(30L);
            should_long((long)ctx_dest.DX) be equal to(40L);
            should_long((long)ctx_dest.E1) be equal to(100L);
            should_long((long)ctx_dest.E2) be equal to(200L);
            should_long((long)ctx_dest.E3) be equal to(300L);

            buffer_reader_destroy(reader);
            buffer_destroy(buf);
        } end

        it("buffer_destroy y buffer_reader_destroy con NULL no producen fallas") {
            buffer_destroy(NULL);
            buffer_reader_destroy(NULL);
            should_bool(true) be truthy;
        } end

        it("buffer_add ignora payload nulo o tamanios menores o iguales a cero") {
            t_buffer* buf = buffer_create();
            int dummy = 123;
            buffer_add(buf, NULL, 10);
            buffer_add(buf, &dummy, 0);
            buffer_add(buf, &dummy, -5);

            should_int(buf->size) be equal to(0);
            should_ptr(buf->stream) be null;

            buffer_destroy(buf);
        } end

        it("Serialización y lectura secuencial de múltiples contextos de ejecución") {
            t_contexto_ejecucion c1, c2;
            memset(&c1, 0, sizeof(t_contexto_ejecucion));
            memset(&c2, 0, sizeof(t_contexto_ejecucion));
            c1.PC = 100;
            c1.AX = 111;
            c2.PC = 200;
            c2.AX = 222;

            t_buffer* buf = buffer_create();
            buffer_add_contexto(buf, &c1);
            buffer_add_contexto(buf, &c2);

            t_buffer_reader* reader = buffer_reader_create(buf);
            t_contexto_ejecucion r1 = buffer_read_contexto(reader);
            t_contexto_ejecucion r2 = buffer_read_contexto(reader);

            should_long((long)r1.PC) be equal to(100L);
            should_long((long)r1.AX) be equal to(111L);
            should_long((long)r2.PC) be equal to(200L);
            should_long((long)r2.AX) be equal to(222L);

            buffer_reader_destroy(reader);
            buffer_destroy(buf);
        } end

        it("Serialización de string extenso (1024 bytes) con caracteres especiales") {
            char long_str[1024];
            memset(long_str, 'A', 1023);
            long_str[1023] = '\0';

            t_buffer* buf = buffer_create();
            buffer_add_string(buf, long_str);

            t_buffer_reader* reader = buffer_reader_create(buf);
            char* recovered = buffer_read_string(reader);

            should_int((int)strlen(recovered)) be equal to(1023);
            should_int(memcmp(long_str, recovered, 1024)) be equal to(0);

            free(recovered);
            buffer_reader_destroy(reader);
            buffer_destroy(buf);
        } end
    } end
}

