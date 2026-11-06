#include "planificador_init.h"
#include "planificador_server.h"
#include "planificador_sched.h"
#include "planificador_syscalls.h"
#include "planificador_proceso_inicial.h"

int main(int argc, char* argv[]) {
    t_contexto_planificador ctx;
    //inicializar_entorno_planificador(&ctx, argv[1]);
    //conectar_con_servidores(&ctx);
    prepararPlanificador(&ctx,argc,argv[1]);
    iniciarPlanificador(&ctx,argv[2]);
    //planificador_cargar_configuracion(&ctx,argc,argv[1]);
    //iniciar_proceso_0(argv[2]);
    // Iniciar el hilo planificador de corto plazo
    //iniciar_hilos_planificadores(&ctx);

    // Procesos para probar los algoritmos (despues sacar)
    // ingresar_proceso_al_sistema(&ctx, "test_job_1");
    // ingresar_proceso_al_sistema(&ctx, "test_job_2");

    // if (argc > 2 && argv[2] != NULL) {
    //     ingresar_proceso_al_sistema(&ctx, argv[2]); // Job inicial
    // }

    // iniciar_servidor_planificador(&ctx);

    return EXIT_SUCCESS;
}
