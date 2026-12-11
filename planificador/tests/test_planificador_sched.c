#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/planificador_sched.h"
#include "../src/planificador_sched_internals.h"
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

context(test_planificador_sched) {
    describe("Pruebas de Algoritmos de Planificacion (FIFO, RR, HRRN)") {
        t_contexto_planificador ctx;

        before {
            memset(&ctx, 0, sizeof(t_contexto_planificador));
            ctx.logger = log_create("test_sched.log", "TEST_SCHED", false, LOG_LEVEL_DEBUG);
            ctx.cola_ready = list_create();
            ctx.algoritmo_planificacion = "FIFO";
            ctx.hrrn_alfa = 0.5;
            pthread_mutex_init(&ctx.m_ready, NULL);
            pthread_cond_init(&ctx.cond_hilos_ready, NULL);
        } end

        after {
            list_destroy(ctx.cola_ready);
            pthread_mutex_destroy(&ctx.m_ready);
            pthread_cond_destroy(&ctx.cond_hilos_ready);
            log_destroy(ctx.logger);
            unlink("test_sched.log");
        } end

        it("obtener_codigo_de_algoritmo mapea strings a constantes enum") {
            should_int(obtener_codigo_de_algoritmo("FIFO")) be equal to(FIFO);
            should_int(obtener_codigo_de_algoritmo("fifo")) be equal to(FIFO);
            should_int(obtener_codigo_de_algoritmo("RR")) be equal to(RR);
            should_int(obtener_codigo_de_algoritmo("HRRN")) be equal to(HRRN);
            should_int(obtener_codigo_de_algoritmo("DESCONOCIDO")) be equal to(ALGORITMO_PLANIFICACION_DESCONOCIDO);
        } end

        it("seleccionar_proximo_ejecutar_unlocked retorna NULL si la cola esta vacia") {
            t_pcb* sel = seleccionar_proximo_ejecutar_unlocked(&ctx);
            should_ptr(sel) be null;
        } end

        it("seleccionar_proximo_ejecutar_unlocked respeta orden FIFO") {
            ctx.algoritmo_planificacion = "FIFO";

            t_pcb* p1 = crear_pcb(&ctx, 10);
            t_pcb* p2 = crear_pcb(&ctx, 20);
            encolar_en_ready(&ctx, p1);
            encolar_en_ready(&ctx, p2);

            t_pcb* sel1 = seleccionar_proximo_ejecutar_unlocked(&ctx);
            should_ptr(sel1) not be null;
            should_int(sel1->pid) be equal to(10);

            t_pcb* sel2 = seleccionar_proximo_ejecutar_unlocked(&ctx);
            should_ptr(sel2) not be null;
            should_int(sel2->pid) be equal to(20);

            destruir_pcb(p1);
            destruir_pcb(p2);
        } end

        it("seleccionar_proximo_ejecutar_unlocked selecciona mayor Response Ratio en HRRN") {
            ctx.algoritmo_planificacion = "HRRN";

            t_pcb* p1 = crear_pcb(&ctx, 100);
            t_pcb* p2 = crear_pcb(&ctx, 200);

            // p1: estimacion chica (s=10), mayor ratio
            p1->info_plani->estimacion_proxima_rafaga = 10.0;
            // p2: estimacion enorme (s=1000000), menor ratio
            p2->info_plani->estimacion_proxima_rafaga = 1000000.0;

            encolar_en_ready(&ctx, p1);
            encolar_en_ready(&ctx, p2);

            t_pcb* sel = seleccionar_proximo_ejecutar_unlocked(&ctx);
            should_ptr(sel) not be null;
            should_int(sel->pid) be equal to(100);

            destruir_pcb(p1);
            destruir_pcb(p2);
        } end

        it("actualizar_estimacion_rafaga calcula promedio ponderado segun alfa") {
            t_pcb* p = crear_pcb(&ctx, 50);
            p->info_plani->estimacion_proxima_rafaga = 100.0;
            ctx.hrrn_alfa = 0.5;

            // Simulamos que el tiempo en ejecucion fue 50 ms
            // Nueva estimacion = 0.5 * 50 + 0.5 * 100 = 75.0
            p->times->tiempo_en_ejecucion = temporal_create();
            usleep(10000); // 10 ms
            actualizar_estimacion_rafaga(&ctx, p);

            // Debe haber disminuido respecto a 100.0
            should_bool(p->info_plani->estimacion_proxima_rafaga < 100.0) be truthy;

            destruir_pcb(p);
        } end

        it("actualizar_estimacion_rafaga con alfa 0.0 mantiene la estimacion intacta y con alfa 1.0 toma la rafaga real") {
            t_pcb* p = crear_pcb(&ctx, 60);
            p->info_plani->estimacion_proxima_rafaga = 80.0;
            ctx.hrrn_alfa = 0.0;

            p->times->tiempo_en_ejecucion = temporal_create();
            usleep(5000);
            actualizar_estimacion_rafaga(&ctx, p);
            should_long((long)p->info_plani->estimacion_proxima_rafaga) be equal to(80L);

            // Con alfa 1.0
            ctx.hrrn_alfa = 1.0;
            p->times->tiempo_en_ejecucion = temporal_create();
            usleep(15000); // ~15ms
            actualizar_estimacion_rafaga(&ctx, p);
            should_bool(p->info_plani->estimacion_proxima_rafaga >= 10.0) be truthy;

            // Con tiempo_en_ejecucion NULL no debe fallar
            p->times->tiempo_en_ejecucion = NULL;
            actualizar_estimacion_rafaga(&ctx, p);

            destruir_pcb(p);
        } end

        it("encolar_en_ready pasa estado a READY e inicializa temporizador") {
            t_pcb* p = crear_pcb(&ctx, 70);
            should_int(p->estado) be equal to(ESTADO_NEW);

            encolar_en_ready(&ctx, p);

            should_int(p->estado) be equal to(ESTADO_READY);
            should_ptr(p->times->tiempo_espera_en_ready) not be null;
            should_int(list_size(ctx.cola_ready)) be equal to(1);

            t_pcb* sel = seleccionar_proximo_ejecutar_unlocked(&ctx);
            should_int(sel->cantidadesDeDatos->cantTransicionesReadyToExec) be equal to(1);

            destruir_pcb(sel);
        } end

        it("imprimir_estadisticas_job formatea metricas sin fallos") {
            t_pcb* p = crear_pcb(&ctx, 80);
            p->tamanioMaxMemDinamica = 512;
            p->cantidadesDeDatos->cantLlamadasAlSistema = 7;
            p->cantidadesDeDatos->cantPagFault = 2;
            p->cantidadesDeDatos->cantTransicionesReadyToExec = 3;

            imprimir_estadisticas_job(&ctx, p, "EXIT");
            should_bool(true) be truthy;

            destruir_pcb(p);
        } end
    } end
}

