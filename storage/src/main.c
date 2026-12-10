#include "storage_utils.h"

#include <signal.h>
#include <stdlib.h>

int main(int argc, char* argv[]) {
    if (argc < 2)
        return EXIT_FAILURE;

    signal(SIGPIPE, SIG_IGN);

    t_contexto_storage ctx;
    inicializar_entorno_storage(&ctx, argv[1]);
    iniciar_servidor_storage(&ctx);

    return EXIT_SUCCESS;
}