#include "storage_utils.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>

static void manejar_senal_salida(int sig) {
    (void)sig;
    solicitar_cierre_storage();
}

int main(int argc, char* argv[]) {
    if (argc < 2)
        return EXIT_FAILURE;

    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = manejar_senal_salida;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    t_contexto_storage ctx;
    inicializar_entorno_storage(&ctx, argv[1]);
    iniciar_servidor_storage(&ctx);
    finalizar_entorno_storage(&ctx);

    return EXIT_SUCCESS;
}