#include "estructuras_core.h"
#include <utils/sockets/sockets.h>
#include <stdlib.h>
#include "core_init.h"
#include "core_client.h"

int main(int argc, char* argv[]) {
    if (argc < 3) return EXIT_FAILURE;
    
    t_contexto_core ctx;
    inicializar_entorno_core(&ctx, argv[1], atoi(argv[2]));
    conectar_con_servidores_core(&ctx);
    iniciar_ciclo_y_esperar_fin(&ctx);
    
    return EXIT_SUCCESS;
}
