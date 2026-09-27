#include "main.h"

int main(int argc, char* argv[]) {
    if (argc < 2) return EXIT_FAILURE;
    
    t_contexto_planificador ctx;
    inicializar_entorno_planificador(&ctx, argv[1]);
    conectar_con_servidores(&ctx);
    //iniciar_proceso_0(argv[2]);
    // Iniciar el hilo planificador de corto plazo
    iniciar_hilos_planificadores(&ctx);

    // Procesos para probar los algoritmos (despues sacar)
    ingresar_proceso_al_sistema(&ctx, 101);
    ingresar_proceso_al_sistema(&ctx, 102);

    iniciar_servidor_planificador(&ctx);


    return EXIT_SUCCESS;
}
