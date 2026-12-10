#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/planificador_syscalls.h"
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

context(test_planificador_syscalls) {
    describe("Pruebas de Syscalls y Temporizador de Quantum en Planificador") {
        t_contexto_planificador ctx;
        int sv[2];

        before {
            memset(&ctx, 0, sizeof(t_contexto_planificador));
            ctx.logger = log_create("test_psys.log", "TEST_PSYS", false, LOG_LEVEL_DEBUG);
            ctx.quantum = 10; // 10 ms para test rápido
            ctx.cores = list_create();

            socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
            t_core* core = malloc(sizeof(t_core));
            core->id = 0;
            core->socket = sv[0];
            core->libre = false;
            core->pid = 77;
            core->dispatch_id = 1;
            list_add(ctx.cores, core);
            pthread_mutex_init(&ctx.m_cores, NULL);
        } end

        after {
            pthread_mutex_destroy(&ctx.m_cores);
            list_destroy_and_destroy_elements(ctx.cores, free);
            close(sv[0]);
            close(sv[1]);
            log_destroy(ctx.logger);
            unlink("test_psys.log");
        } end

        it("hilo_timer_quantum envia FIN_QUANTUM si el proceso sigue ejecutando en el core") {
            t_argumentos_quantum* args = malloc(sizeof(t_argumentos_quantum));
            args->ctx = &ctx;
            args->core_id = 0;
            args->pid = 77;
            args->dispatch_id = 1;

            hilo_timer_quantum(args);

            int op = recibir_operacion(sv[1]);
            should_int(op) be equal to(FIN_QUANTUM);
        } end

        it("hilo_timer_quantum no envia interrupcion si el proceso ya desocupo el core") {
            marcar_core_libre(&ctx, 0);

            t_argumentos_quantum* args = malloc(sizeof(t_argumentos_quantum));
            args->ctx = &ctx;
            args->core_id = 0;
            args->pid = 77;
            args->dispatch_id = 1;

            hilo_timer_quantum(args);

            // Verificamos que el socket sigue vacio
            int val;
            ssize_t n = recv(sv[1], &val, sizeof(int), MSG_DONTWAIT);
            should_bool(n < 0) be truthy;
        } end

        it("hilo_manejo_checkpoint finaliza el Job ante fallo de LOAD_CHECKPOINT y mantiene vivo ante fallo de DELETE_CHECKPOINT") {
            int sv_placa[2], sv_storage[2];
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_storage);

            ctx.socket_placa = sv_placa[0];
            ctx.socket_storage = sv_storage[0];
            ctx.algoritmo_planificacion = "FIFO";
            ctx.cola_blocked = list_create();
            ctx.cola_ready = list_create();
            ctx.cola_exit = list_create();
            pthread_mutex_init(&ctx.m_blocked, NULL);
            pthread_mutex_init(&ctx.m_ready, NULL);
            pthread_mutex_init(&ctx.m_exit, NULL);
            pthread_mutex_init(&ctx.m_placa_sync, NULL);
            pthread_mutex_init(&ctx.m_storage_sync, NULL);
            pthread_cond_init(&ctx.cond_hilos_ready, NULL);
            sem_init(&ctx.sem_multiprogramacion, 0, 0);

            // 1. LOAD_CHECKPOINT con CHECKPOINT_ERROR debe finalizar el Job
            t_pcb* pcb_load = crear_pcb(&ctx, 81);
            pcb_load->estado = ESTADO_BLOCKED;
            list_add(ctx.cola_blocked, pcb_load);

            t_buffer* resp_err1 = buffer_create();
            enviar_paquete(sv_storage[1], CHECKPOINT_ERROR, resp_err1);
            buffer_destroy(resp_err1);

            t_syscall_args* args_load = malloc(sizeof(t_syscall_args));
            args_load->ctx = &ctx;
            args_load->pcb = pcb_load;
            args_load->operacion = SYSCALL_LOAD_CHECKPOINT;
            args_load->param = strdup("inexistente");
            args_load->fisicas = list_create();

            hilo_manejo_checkpoint(args_load);

            should_int(pcb_load->estado) be equal to(ESTADO_EXIT);
            should_int(list_size(ctx.cola_exit)) be equal to(1);
            should_int(list_size(ctx.cola_ready)) be equal to(0);

            // Consumir pedidos enviados a Storage y Placa (DESLOCKEO_PAGINAS + FINALIZAR_JOB)
            should_int(recibir_operacion(sv_storage[1])) be equal to(CARGAR_CHECKPOINT);
            buffer_destroy(recibir_buffer(sv_storage[1]));
            should_int(recibir_operacion(sv_placa[1])) be equal to(DESLOCKEO_PAGINAS);
            buffer_destroy(recibir_buffer(sv_placa[1]));
            should_int(recibir_operacion(sv_placa[1])) be equal to(FINALIZAR_JOB);
            buffer_destroy(recibir_buffer(sv_placa[1]));

            int sem_val = 0;
            sem_getvalue(&ctx.sem_multiprogramacion, &sem_val);
            should_int(sem_val) be equal to(1);

            // 2. DELETE_CHECKPOINT con CHECKPOINT_ERROR NO debe finalizar el Job (vuelve a READY)
            t_pcb* pcb_del = crear_pcb(&ctx, 82);
            pcb_del->estado = ESTADO_BLOCKED;
            list_add(ctx.cola_blocked, pcb_del);

            t_buffer* resp_err2 = buffer_create();
            enviar_paquete(sv_storage[1], CHECKPOINT_ERROR, resp_err2);
            buffer_destroy(resp_err2);

            t_syscall_args* args_del = malloc(sizeof(t_syscall_args));
            args_del->ctx = &ctx;
            args_del->pcb = pcb_del;
            args_del->operacion = SYSCALL_DELETE_CHECKPOINT;
            args_del->param = strdup("inexistente");
            args_del->fisicas = list_create();

            hilo_manejo_checkpoint(args_del);

            should_int(pcb_del->estado) be equal to(ESTADO_READY);
            should_int(list_size(ctx.cola_ready)) be equal to(1);
            should_int(recibir_operacion(sv_storage[1])) be equal to(ELIMINAR_CHECKPOINT);
            buffer_destroy(recibir_buffer(sv_storage[1]));

            // Limpieza
            destruir_pcb(pcb_load);
            destruir_pcb(pcb_del);
            list_destroy(ctx.cola_blocked);
            list_destroy(ctx.cola_ready);
            list_destroy(ctx.cola_exit);
            pthread_mutex_destroy(&ctx.m_blocked);
            pthread_mutex_destroy(&ctx.m_ready);
            pthread_mutex_destroy(&ctx.m_exit);
            pthread_mutex_destroy(&ctx.m_placa_sync);
            pthread_mutex_destroy(&ctx.m_storage_sync);
            pthread_cond_destroy(&ctx.cond_hilos_ready);
            sem_destroy(&ctx.sem_multiprogramacion);
            close(sv_placa[0]);
            close(sv_placa[1]);
            close(sv_storage[0]);
            close(sv_storage[1]);
        } end
    } end
}
