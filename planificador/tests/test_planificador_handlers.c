#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/planificador_handlers.h"
#include "../src/planificador_sched.h"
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

context(test_planificador_handlers) {
    describe("Pruebas de Manejadores de Eventos del Planificador") {
        t_contexto_planificador ctx;
        int sv_core[2];
        int sv_placa[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_planificador));
            ctx.logger = log_create("test_phandlers.log", "TEST_PHANDLERS", false, LOG_LEVEL_DEBUG);
            ctx.cola_exec = list_create();
            ctx.cola_ready = list_create();
            ctx.cola_exit = list_create();
            ctx.cola_blocked = list_create();
            ctx.algoritmo_planificacion = "FIFO";
            ctx.quantum = 100;
            ctx.hrrn_alfa = 0.5;

            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_core);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            ctx.socket_placa = sv_placa[0];

            for (int i = 0; i < 10; i++) {
                ctx.core_libre[i] = true;
                ctx.core_pid[i] = -1;
            }

            pthread_mutex_init(&ctx.m_exec, NULL);
            pthread_mutex_init(&ctx.m_ready, NULL);
            pthread_mutex_init(&ctx.m_exit, NULL);
            pthread_mutex_init(&ctx.m_blocked, NULL);
            pthread_mutex_init(&ctx.m_cores, NULL);
            pthread_mutex_init(&ctx.m_placa_sync, NULL);
            pthread_cond_init(&ctx.cond_hilos_ready, NULL);
            sem_init(&ctx.sem_cores_libres, 0, 0);
            sem_init(&ctx.sem_multiprogramacion, 0, 10);
        } end

        after {
            list_destroy(ctx.cola_exec);
            list_destroy(ctx.cola_ready);
            list_destroy(ctx.cola_exit);
            list_destroy(ctx.cola_blocked);
            pthread_mutex_destroy(&ctx.m_exec);
            pthread_mutex_destroy(&ctx.m_ready);
            pthread_mutex_destroy(&ctx.m_exit);
            pthread_mutex_destroy(&ctx.m_blocked);
            pthread_mutex_destroy(&ctx.m_cores);
            pthread_mutex_destroy(&ctx.m_placa_sync);
            pthread_cond_destroy(&ctx.cond_hilos_ready);
            sem_destroy(&ctx.sem_cores_libres);
            sem_destroy(&ctx.sem_multiprogramacion);
            close(sv_core[0]);
            close(sv_core[1]);
            close(sv_placa[0]);
            close(sv_placa[1]);
            log_destroy(ctx.logger);
            unlink("test_phandlers.log");
        } end

        it("manejar_fin_quantum reencola PCB a READY y libera core") {
            t_pcb* pcb = crear_pcb(&ctx, 1);
            pcb->estado = ESTADO_EXEC;
            list_add(ctx.cola_exec, pcb);

            ctx.core_libre[0] = false;
            ctx.core_pid[0] = 1;

            // Enviamos contexto desde el Core simulado
            t_contexto_ejecucion regs;
            memset(&regs, 0, sizeof(t_contexto_ejecucion));
            regs.PC = 15;
            regs.AX = 99;

            t_buffer* buf = buffer_create();
            buffer_add_int(buf, 1); // PID
            buffer_add_contexto(buf, &regs);
            enviar_paquete(sv_core[1], FIN_QUANTUM, buf);
            buffer_destroy(buf);

            // Consumimos op_code
            recibir_operacion(sv_core[0]);
            manejar_fin_quantum(&ctx, sv_core[0], 0);

            should_int(list_size(ctx.cola_exec)) be equal to(0);
            should_int(list_size(ctx.cola_ready)) be equal to(1);
            should_bool(ctx.core_libre[0]) be truthy;
            should_long((long)pcb->registros.PC) be equal to(15L);
            should_long((long)pcb->registros.AX) be equal to(99L);
            should_int(pcb->estado) be equal to(ESTADO_READY);

            destruir_pcb(pcb);
        } end

        it("manejar_fin_proceso pasa PCB a EXIT y notifica a Placa") {
            t_pcb* pcb = crear_pcb(&ctx, 2);
            pcb->estado = ESTADO_EXEC;
            list_add(ctx.cola_exec, pcb);

            ctx.core_libre[1] = false;
            ctx.core_pid[1] = 2;

            t_contexto_ejecucion regs;
            memset(&regs, 0, sizeof(t_contexto_ejecucion));
            regs.PC = 25;

            t_buffer* buf = buffer_create();
            buffer_add_int(buf, 2); // PID
            buffer_add_contexto(buf, &regs);
            enviar_paquete(sv_core[1], FIN_PROCESO, buf);
            buffer_destroy(buf);

            recibir_operacion(sv_core[0]);
            manejar_fin_proceso(&ctx, sv_core[0], 1);

            should_int(list_size(ctx.cola_exec)) be equal to(0);
            should_int(list_size(ctx.cola_exit)) be equal to(1);
            should_bool(ctx.core_libre[1]) be truthy;
            should_int(pcb->estado) be equal to(ESTADO_EXIT);

            // Verificamos que se envio FINALIZAR_JOB a Placa
            int op_placa = recibir_operacion(sv_placa[1]);
            should_int(op_placa) be equal to(FINALIZAR_JOB);
            t_buffer* b_placa = recibir_buffer(sv_placa[1]);
            buffer_destroy(b_placa);

            destruir_pcb(pcb);
        } end
    } end
}
