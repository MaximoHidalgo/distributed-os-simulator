#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "../src/planificador_handlers.h"
#include "../src/planificador_sched.h"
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

static bool core_libre_por_id(t_contexto_planificador* ctx, int core_id) {
    for (int i = 0; i < list_size(ctx->cores); i++) {
        t_core* core = list_get(ctx->cores, i);
        if (core->id == core_id) return core->libre;
    }
    return false;
}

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
            ctx.cores = list_create();
            ctx.algoritmo_planificacion = "FIFO";
            ctx.quantum = 100;
            ctx.hrrn_alfa = 0.5;

            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_core);
            socketpair(AF_UNIX, SOCK_STREAM, 0, sv_placa);
            ctx.socket_placa = sv_placa[0];

            pthread_mutex_init(&ctx.m_exec, NULL);
            pthread_mutex_init(&ctx.m_ready, NULL);
            pthread_mutex_init(&ctx.m_exit, NULL);
            pthread_mutex_init(&ctx.m_blocked, NULL);
            pthread_mutex_init(&ctx.m_cores, NULL);
            pthread_mutex_init(&ctx.m_placa_sync, NULL);
            for (int i = 0; i < 10; i++) {
                t_core* core = malloc(sizeof(t_core));
                core->id = i;
                core->socket = sv_core[0];
                core->libre = true;
                core->pid = -1;
                list_add(ctx.cores, core);
            }
            pthread_cond_init(&ctx.cond_hilos_ready, NULL);
            sem_init(&ctx.sem_cores_libres, 0, 0);
            sem_init(&ctx.sem_multiprogramacion, 0, 10);
        } end

        after {
            list_destroy(ctx.cola_exec);
            list_destroy(ctx.cola_ready);
            list_destroy(ctx.cola_exit);
            list_destroy(ctx.cola_blocked);
            list_destroy_and_destroy_elements(ctx.cores, free);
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

            marcar_core_ejecutando(&ctx, 0, 1);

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
            should_bool(core_libre_por_id(&ctx, 0)) be truthy;
            should_long((long)pcb->registros.PC) be equal to(15L);
            should_long((long)pcb->registros.AX) be equal to(99L);
            should_int(pcb->estado) be equal to(ESTADO_READY);

            destruir_pcb(pcb);
        } end

        it("manejar_fin_proceso pasa PCB a EXIT y notifica a Placa") {
            t_pcb* pcb = crear_pcb(&ctx, 2);
            pcb->estado = ESTADO_EXEC;
            list_add(ctx.cola_exec, pcb);

            marcar_core_ejecutando(&ctx, 1, 2);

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
            should_bool(core_libre_por_id(&ctx, 1)) be truthy;
            should_int(pcb->estado) be equal to(ESTADO_EXIT);

            // Verificamos que se envio FINALIZAR_JOB a Placa
            int op_placa = recibir_operacion(sv_placa[1]);
            should_int(op_placa) be equal to(FINALIZAR_JOB);
            t_buffer* b_placa = recibir_buffer(sv_placa[1]);
            buffer_destroy(b_placa);

            destruir_pcb(pcb);
        } end

        it("manejar_alloc propaga pedido a Placa y responde direccion logica a Core") {
            t_pcb* pcb = crear_pcb(&ctx, 5);
            list_add(ctx.cola_exec, pcb);

            // 1. Simular respuesta exitosa de Placa y paquete con dir 256
            enviar_codigo(sv_placa[1], OPERACION_ASIGNAR_ESPACIO_EXITOSO);
            t_buffer* b_placa_resp = buffer_create();
            buffer_add_int(b_placa_resp, 256);
            enviar_paquete(sv_placa[1], DIRECCION_ASIGNADA, b_placa_resp);
            buffer_destroy(b_placa_resp);

            // Core envia pedido de ALLOC
            t_buffer* b_core = buffer_create();
            buffer_add_int(b_core, 5);  // PID
            buffer_add_int(b_core, 64); // Size
            enviar_paquete(sv_core[1], SYSCALL_ALLOC, b_core);
            buffer_destroy(b_core);

            recibir_operacion(sv_core[0]);
            manejar_alloc(&ctx, sv_core[0]);

            // Core recibe una respuesta exitosa de ALLOC con dir_logica
            int op_asig = recibir_operacion(sv_core[1]);
            should_int(op_asig) be equal to(OPERACION_SYSCALL_ALLOC_EXITOSO);
            t_buffer* resp_core = recibir_buffer(sv_core[1]);
            t_buffer_reader* r = buffer_reader_create(resp_core);
            int dir_rec = buffer_read_int(r);
            should_int(dir_rec) be equal to(256);
            buffer_reader_destroy(r);
            buffer_destroy(resp_core);

            // Consumir el pedido enviado a Placa
            recibir_operacion(sv_placa[1]);
            t_buffer* b_p = recibir_buffer(sv_placa[1]);
            buffer_destroy(b_p);

            destruir_pcb(pcb);
            list_clean(ctx.cola_exec);
        } end

        it("manejar_alloc con fallo en Placa responde fallo de ALLOC a Core") {
            t_pcb* pcb = crear_pcb(&ctx, 6);
            list_add(ctx.cola_exec, pcb);

            // Placa responde fallo al asignar espacio
            enviar_codigo(sv_placa[1], OPERACION_ASIGNAR_ESPACIO_FALLIDO);

            t_buffer* b_core = buffer_create();
            buffer_add_int(b_core, 6);
            buffer_add_int(b_core, 1024);
            enviar_paquete(sv_core[1], SYSCALL_ALLOC, b_core);
            buffer_destroy(b_core);

            recibir_operacion(sv_core[0]);
            manejar_alloc(&ctx, sv_core[0]);

            int cod_hs = recibir_operacion(sv_core[1]);
            should_int(cod_hs) be equal to(OPERACION_SYSCALL_ALLOC_FALLIDO);

            recibir_operacion(sv_placa[1]);
            t_buffer* b_p = recibir_buffer(sv_placa[1]);
            buffer_destroy(b_p);

            destruir_pcb(pcb);
            list_clean(ctx.cola_exec);
        } end

        it("manejar_alloc rechaza una respuesta Placa con opcode inesperado") {
            t_pcb* pcb = crear_pcb(&ctx, 8);
            list_add(ctx.cola_exec, pcb);

            enviar_codigo(sv_placa[1], OPERACION_ASIGNAR_ESPACIO_EXITOSO);
            t_buffer* respuesta_inesperada = buffer_create();
            buffer_add_int(respuesta_inesperada, 123);
            enviar_paquete(sv_placa[1], MENSAJE, respuesta_inesperada);
            buffer_destroy(respuesta_inesperada);

            t_buffer* b_core = buffer_create();
            buffer_add_int(b_core, 8);
            buffer_add_int(b_core, 64);
            enviar_paquete(sv_core[1], SYSCALL_ALLOC, b_core);
            buffer_destroy(b_core);

            recibir_operacion(sv_core[0]);
            manejar_alloc(&ctx, sv_core[0]);

            int respuesta_core = recibir_operacion(sv_core[1]);
            should_int(respuesta_core) be equal to(OPERACION_SYSCALL_ALLOC_ERROR_PROTOCOLO);
            should_string(pcb->motivo_fin) be equal to("ERROR_PROTOCOLO_PLACA");

            recibir_operacion(sv_placa[1]);
            t_buffer* pedido_placa = recibir_buffer(sv_placa[1]);
            buffer_destroy(pedido_placa);

            destruir_pcb(pcb);
            list_clean(ctx.cola_exec);
        } end

        it("manejar_free propaga pedido a Placa y confirma liberacion a Core") {
            t_pcb* pcb = crear_pcb(&ctx, 7);
            list_add(ctx.cola_exec, pcb);

            // Placa responde confirmacion
            enviar_codigo(sv_placa[1], OPERACION_LIBERAR_ESPACIO_EXITOSO);

            t_buffer* b_core = buffer_create();
            buffer_add_int(b_core, 7);
            buffer_add_int(b_core, 256);
            enviar_paquete(sv_core[1], SYSCALL_FREE, b_core);
            buffer_destroy(b_core);

            recibir_operacion(sv_core[0]);
            manejar_free(&ctx, sv_core[0]);

            int op_lib = recibir_operacion(sv_core[1]);
            should_int(op_lib) be equal to(OPERACION_SYSCALL_FREE_EXITOSO);
            t_buffer* b_resp = recibir_buffer(sv_core[1]);
            buffer_destroy(b_resp);

            recibir_operacion(sv_placa[1]);
            t_buffer* b_p = recibir_buffer(sv_placa[1]);
            buffer_destroy(b_p);

            destruir_pcb(pcb);
            list_clean(ctx.cola_exec);
        } end


        it("manejar_page_fault desaloja PCB a BLOCKED, incrementa cantPagFault y libera core") {
            t_pcb* pcb = crear_pcb(&ctx, 8);
            pcb->estado = ESTADO_EXEC;
            list_add(ctx.cola_exec, pcb);

            marcar_core_ejecutando(&ctx, 3, 8);

            t_contexto_ejecucion regs;
            memset(&regs, 0, sizeof(t_contexto_ejecucion));
            regs.PC = 12;

            t_buffer* b_pf = buffer_create();
            buffer_add_int(b_pf, 8); // PID
            buffer_add_int(b_pf, 2); // Pagina de fallo
            buffer_add_contexto(b_pf, &regs);
            enviar_paquete(sv_core[1], PAGE_FAULT, b_pf);
            buffer_destroy(b_pf);

            recibir_operacion(sv_core[0]);
            manejar_page_fault(&ctx, sv_core[0], 3);

            should_int(list_size(ctx.cola_exec)) be equal to(0);
            should_int(list_size(ctx.cola_blocked)) be equal to(1);
            should_int(pcb->cantidadesDeDatos->cantPagFault) be equal to(1);
            should_int(pcb->estado) be equal to(ESTADO_BLOCKED);
            should_bool(core_libre_por_id(&ctx, 3)) be truthy;

            // Consumir el pedido RESOLVER_PAGE_FAULT que hilo_resolver_page_fault enviara a Placa
            // y responderle para que el hilo termine limpiamente
            int op_placa = recibir_operacion(sv_placa[1]);
            should_int(op_placa) be equal to(RESOLVER_PAGE_FAULT);
            t_buffer* b_placa = recibir_buffer(sv_placa[1]);
            buffer_destroy(b_placa);

            t_buffer* resp_placa = buffer_create();
            enviar_paquete(sv_placa[1], RESOLVER_PAGE_FAULT, resp_placa);
            buffer_destroy(resp_placa);

            for (int i = 0; i < 50; i++) {
                pthread_mutex_lock(&ctx.m_ready);
                if (list_size(ctx.cola_ready) > 0) {
                    pthread_mutex_unlock(&ctx.m_ready);
                    break;
                }
                pthread_mutex_unlock(&ctx.m_ready);
                usleep(2000);
            }

            pthread_mutex_lock(&ctx.m_ready);
            t_pcb* pcb_listo = list_remove(ctx.cola_ready, 0);
            pthread_mutex_unlock(&ctx.m_ready);
            if (pcb_listo) destruir_pcb(pcb_listo);
        } end
    } end
}

