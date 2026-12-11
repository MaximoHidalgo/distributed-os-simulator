#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/placa_server.h"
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

context(test_placa_server) {
    describe("Pruebas de Inicializacion de Sockets de Placa Server") {

        it("abrir_conexion en puerto disponible retorna descriptor de socket valido") {
            int sock = abrir_conexion("9876");
            should_bool(sock >= 0) be truthy;
            liberarSocket(sock);
        } end

        it("abrir_conexion en puerto privilegiado sin root maneja error") {
            // Puerto 1 es privilegiado (<1024) y falla en bind si no es root
            int sock = abrir_conexion("1");
            should_bool(sock == -1) be truthy;
            if (sock >= 0) liberarSocket(sock);
        } end
    } end
}
