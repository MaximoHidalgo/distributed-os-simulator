#include "planificador_init.h"
#include "planificador_server.h"
#include "planificador_sched.h"
#include "planificador_syscalls.h"
#include "planificador_proceso_inicial.h"

int main(int argc, char* argv[]) {
    t_contexto_planificador ctx;
    //inicializar_entorno_planificador(&ctx, argv[1]);
    //conectar_con_servidores(&ctx);
    planificador_cargar_configuracion(&ctx,argc,argv[1]);
    //iniciar_proceso_0(argv[2]);
    // Iniciar el hilo planificador de corto plazo
    iniciar_hilos_planificadores(&ctx);

    // Procesos para probar los algoritmos (despues sacar)
    // ingresar_proceso_al_sistema(&ctx, "test_job_1");
    // ingresar_proceso_al_sistema(&ctx, "test_job_2");

    iniciar_servidor_planificador(&ctx);
    // iniciar_proceso_0(&ctx, argv[2]); // Ya lo iniciaremos bien
    ingresar_proceso_al_sistema(&ctx, argv[2]); // Job inicial

    return EXIT_SUCCESS;
}
