#include "placa_utils.h"
#include "placa_consola.h"
#include "placa_init.h"
#include "placa_server.h"
#include <signal.h>

int main(int argc, char* argv[]) {
    if (argc < 2) return EXIT_FAILURE;

    signal(SIGPIPE, SIG_IGN);
    
    t_contexto_placa ctx;
    inicializar_entorno_placa(&ctx, argv[1]);
    iniciar_consola_placa(&ctx);
    iniciar_servidor_placa(&ctx);
    
    return EXIT_SUCCESS;
}
