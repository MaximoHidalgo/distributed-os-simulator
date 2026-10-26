#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/proceso.h"
#include "../src/estructuras_planificador.h"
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

context(test_planificador_proceso) {
    describe("Pruebas de Estructuras y Ciclo de Vida de Procesos (PCB)") {
        t_contexto_planificador ctx;

        before {
            memset(&ctx, 0, sizeof(t_contexto_planificador));
            ctx.logger = log_create("test_proc.log", "TEST_PROC", false, LOG_LEVEL_DEBUG);
            ctx.quantum = 100;
            ctx.estimacion_inicial = 50.0;
            ctx.cola_exec = list_create();

            for (int i = 0; i < 10; i++) {
                ctx.core_libre[i] = true;
                ctx.core_pid[i] = -1;
                ctx.socket_cores[i] = i + 10;
            }
            pthread_mutex_init(&ctx.m_cores, NULL);
            pthread_mutex_init(&ctx.m_exec, NULL);
        } end

        after {
            list_destroy(ctx.cola_exec);
            pthread_mutex_destroy(&ctx.m_cores);
            pthread_mutex_destroy(&ctx.m_exec);
            log_destroy(ctx.logger);
            unlink("test_proc.log");
        } end

        it("inicializar_contexto_ejecucion pone todos los registros en 0") {
            t_contexto_ejecucion c;
            memset(&c, 0xFF, sizeof(t_contexto_ejecucion));
            inicializar_contexto_ejecucion(&c);

            should_long((long)c.PC) be equal to(0L);
            should_long((long)c.AX) be equal to(0L);
            should_long((long)c.BX) be equal to(0L);
            should_long((long)c.CX) be equal to(0L);
            should_long((long)c.DX) be equal to(0L);
            should_long((long)c.P0) be equal to(0L);
            should_long((long)c.E1) be equal to(0L);
        } end

        it("crear_pcb inicializa PID, estado NEW y estructuras temporales") {
            t_pcb* pcb = crear_pcb(&ctx, 42);
            should_ptr(pcb) not be null;
            should_int(pcb->pid) be equal to(42);
            should_int(pcb->estado) be equal to(ESTADO_NEW);
            should_int(pcb->quantum) be equal to(100);
            should_ptr(pcb->cantidadesDeDatos) not be null;
            should_ptr(pcb->info_plani) not be null;

            free(pcb->info_plani);
            free(pcb->cantidadesDeDatos);
            free(pcb);
        } end

        it("buscar_pcb_en_cola y remover_de_cola_por_pid operan sobre listas") {
            t_list* lista = list_create();
            t_pcb* p1 = crear_pcb(&ctx, 1);
            t_pcb* p2 = crear_pcb(&ctx, 2);
            t_pcb* p3 = crear_pcb(&ctx, 3);

            list_add(lista, p1);
            list_add(lista, p2);
            list_add(lista, p3);

            // Buscar
            t_pcb* encontrado = buscar_pcb_en_cola(lista, 2);
            should_ptr(encontrado) not be null;
            should_int(encontrado->pid) be equal to(2);

            t_pcb* no_existe = buscar_pcb_en_cola(lista, 999);
            should_ptr(no_existe) be null;

            // Remover
            t_pcb* removido = remover_de_cola_por_pid(lista, 2);
            should_ptr(removido) not be null;
            should_int(removido->pid) be equal to(2);
            should_int(list_size(lista)) be equal to(2);

            // Verificar que ya no está
            should_ptr(buscar_pcb_en_cola(lista, 2)) be null;

            free(p1->info_plani); free(p1->cantidadesDeDatos); free(p1);
            free(p2->info_plani); free(p2->cantidadesDeDatos); free(p2);
            free(p3->info_plani); free(p3->cantidadesDeDatos); free(p3);
            list_destroy(lista);
        } end

        it("obtener_core_libre retorna el indice del primer core disponible") {
            int core = obtener_core_libre(&ctx);
            should_int(core) be equal to(0);

            // Ocupamos cores 0 y 1
            ctx.core_libre[0] = false;
            ctx.core_libre[1] = false;

            int siguiente = obtener_core_libre(&ctx);
            should_int(siguiente) be equal to(2);

            // Ocupamos todos los cores
            for (int i = 0; i < 10; i++) ctx.core_libre[i] = false;
            int ninguno = obtener_core_libre(&ctx);
            should_int(ninguno) be equal to(-1);
        } end
    } end
}
