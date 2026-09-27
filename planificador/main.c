#include "main.h"

int main(int argc, char* argv[]) {
    t_contexto_comunicacion ctx;
    //inicializar_entorno_planificador(&ctx, argv[1]);
    //conectar_con_servidores(&ctx);
    prepararConfiguraciones(&ctx,argc,argv[1]);
    //iniciar_proceso_0(argv[2]);
    // Iniciar el hilo planificador de corto plazo
    iniciar_hilos_planificadores(&ctx);

    // Procesos para probar los algoritmos (despues sacar)
    ingresar_proceso_al_sistema(&ctx, 101);
    ingresar_proceso_al_sistema(&ctx, 102);

    iniciar_servidor_planificador(&ctx);
    iniciar_proceso_0(&ctx, argv[2]);
    return EXIT_SUCCESS;
}
