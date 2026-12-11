#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/proceso.h"
#include "../src/estructuras_planificador.h"
#include "../src/planificador_core.h"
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
            ctx.cores = list_create();
            pthread_mutex_init(&ctx.m_cores, NULL);

            for (int i = 0; i < 10; i++) {
                t_core* core = malloc(sizeof(t_core));
                core->id = i;
                core->socket = i + 10;
                core->libre = true;
                core->pid = -1;
                list_add(ctx.cores, core);
            }
            pthread_mutex_init(&ctx.m_exec, NULL);
        } end

        after {
            list_destroy(ctx.cola_exec);
            list_destroy_and_destroy_elements(ctx.cores, free);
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

            destruir_pcb(pcb);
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

            destruir_pcb(p1);
            destruir_pcb(p2);
            destruir_pcb(p3);
            list_destroy(lista);
        } end

        it("obtener_core_libre retorna el ID del primer core disponible") {
            int core = obtener_core_libre(&ctx);
            should_int(core) be equal to(0);

            // Ocupamos cores 0 y 1
            marcar_core_ejecutando(&ctx, 0, 1);
            marcar_core_ejecutando(&ctx, 1, 2);

            int siguiente = obtener_core_libre(&ctx);
            should_int(siguiente) be equal to(2);

            // Ocupamos todos los cores
            for (int i = 2; i < 10; i++) marcar_core_ejecutando(&ctx, i, i);
            int ninguno = obtener_core_libre(&ctx);
            should_int(ninguno) be equal to(-1);
        } end

        it("destruir_pcb tolera punteros nulos de forma segura") {
            destruir_pcb(NULL);

            t_pcb* pcb_parcial = malloc(sizeof(t_pcb));
            memset(pcb_parcial, 0, sizeof(t_pcb));
            destruir_pcb(pcb_parcial);

            should_bool(true) be truthy;
        } end

        it("incrementar_syscall e incrementar_alloc actualizan metricas de proceso en cola_exec") {
            t_pcb* pcb = crear_pcb(&ctx, 100);
            list_add(ctx.cola_exec, pcb);

            incrementar_syscall(&ctx, 100);
            incrementar_syscall(&ctx, 100);
            should_int(pcb->cantidadesDeDatos->cantLlamadasAlSistema) be equal to(2);

            incrementar_alloc(&ctx, 100, 256);
            incrementar_alloc(&ctx, 100, 128);
            should_int(pcb->tamanioMaxMemDinamica) be equal to(384);

            // Operar sobre PID inexistente no debe alterar nada ni fallar
            incrementar_syscall(&ctx, 999);
            incrementar_alloc(&ctx, 999, 100);

            destruir_pcb(pcb);
            list_clean(ctx.cola_exec);
        } end

        it("remover_de_cola_por_pid maneja listas vacias, inicio y fin de cola") {
            t_list* cola = list_create();
            should_ptr(remover_de_cola_por_pid(cola, 1)) be null;

            t_pcb* p1 = crear_pcb(&ctx, 10);
            t_pcb* p2 = crear_pcb(&ctx, 20);
            list_add(cola, p1);
            list_add(cola, p2);

            // Remover el primer elemento
            t_pcb* r1 = remover_de_cola_por_pid(cola, 10);
            should_ptr(r1) not be null;
            should_int(r1->pid) be equal to(10);
            should_int(list_size(cola)) be equal to(1);

            // Remover el ultimo elemento restante
            t_pcb* r2 = remover_de_cola_por_pid(cola, 20);
            should_ptr(r2) not be null;
            should_int(r2->pid) be equal to(20);
            should_int(list_size(cola)) be equal to(0);

            destruir_pcb(p1);
            destruir_pcb(p2);
            list_destroy(cola);
        } end

        it("ingresar_proceso_al_sistema crea PCB en NEW, avisa a Placa y señaliza semaforo") {
            int sv_placa[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            ctx.socket_placa = sv_placa[0];
            ctx.cola_new = list_create();
            pthread_mutex_init(&ctx.m_new, NULL);
            pthread_mutex_init(&ctx.m_placa_sync, NULL);
            sem_init(&ctx.sem_new_jobs, 0, 0);

            // Simular ACK de Placa al procesar CREAR_JOB
            enviar_codigo(sv_placa[1], CREAR_JOB);

            ingresar_proceso_al_sistema(&ctx, "test_job.asm");

            should_int(list_size(ctx.cola_new)) be equal to(1);
            t_pcb* nuevo = list_get(ctx.cola_new, 0);
            should_int(nuevo->estado) be equal to(ESTADO_NEW);

            // Verificar paquete enviado a Placa
            int op_placa = recibir_operacion(sv_placa[1]);
            should_int(op_placa) be equal to(CREAR_JOB);
            t_buffer* buf = recibir_buffer(sv_placa[1]);
            t_buffer_reader* r = buffer_reader_create(buf);
            int pid_rec = buffer_read_int(r);
            should_int(pid_rec) be equal to(nuevo->pid);
            char* path_rec = buffer_read_string(r);
            should_string(path_rec) be equal to("test_job.asm");
            free(path_rec);
            buffer_reader_destroy(r);
            buffer_destroy(buf);

            // Limpieza
            destruir_pcb(nuevo);
            list_destroy(ctx.cola_new);
            pthread_mutex_destroy(&ctx.m_new);
            pthread_mutex_destroy(&ctx.m_placa_sync);
            sem_destroy(&ctx.sem_new_jobs);
            close(sv_placa[0]);
            close(sv_placa[1]);
        } end

        it("registrar_alloc y registrar_free calculan el pico maximo real de memoria dinamica") {
            t_pcb* pcb = crear_pcb(&ctx, 50);
            list_add(ctx.cola_exec, pcb);

            registrar_alloc(&ctx, 50, 0, 128);
            registrar_alloc(&ctx, 50, 128, 256);
            should_int(pcb->tamanioActualMemDinamica) be equal to(384);
            should_int(pcb->tamanioMaxMemDinamica) be equal to(384);

            registrar_free(&ctx, 50, 128);
            should_int(pcb->tamanioActualMemDinamica) be equal to(128);
            should_int(pcb->tamanioMaxMemDinamica) be equal to(384);

            // Nuevo alloc menor al liberado no debe superar el pico previo
            registrar_alloc(&ctx, 50, 512, 64);
            should_int(pcb->tamanioActualMemDinamica) be equal to(192);
            should_int(pcb->tamanioMaxMemDinamica) be equal to(384);

            // Nuevo alloc que si supera el pico previo actualiza el maximo
            registrar_alloc(&ctx, 50, 1024, 300);
            should_int(pcb->tamanioActualMemDinamica) be equal to(492);
            should_int(pcb->tamanioMaxMemDinamica) be equal to(492);

            list_remove_element(ctx.cola_exec, pcb);
            destruir_pcb(pcb);
        } end
    } end
}

