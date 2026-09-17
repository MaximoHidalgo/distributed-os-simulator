#include "main.h"

int main(int argc, char* argv[]) {
    if (argc < 2) return EXIT_FAILURE;
    
    t_contexto_planificador ctx;
    inicializar_entorno_planificador(&ctx, argv[1]);
    conectar_con_servidores(&ctx);
    //iniciar_proceso_0(argv[2]);
    iniciar_servidor_planificador(&ctx);
        
    return EXIT_SUCCESS;
}
