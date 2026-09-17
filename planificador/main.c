#include "planificador_utils.h"

int main(int argc, char* argv[]) {
    if (argc < 2) return EXIT_FAILURE;
    
    t_contexto_planificador ctx;
    inicializar_entorno_planificador(&ctx, argv[1]);

    // Iniciar el hilo planificador de corto plazo
    iniciar_hilos_planificadores(&ctx);

    // Pruebas de simulación para el Checkpoint 2 (Generar 2 procesos de prueba)
    crear_proceso_demo(&ctx, 101);
    crear_proceso_demo(&ctx, 102);

    iniciar_servidor_planificador(&ctx);

    return EXIT_SUCCESS;
}
