#include "placa_utils.h"
#include "placa_consola.h"
#include "placa_init.h"
#include "placa_server.h"
#include <signal.h>
#include <string.h>

static void manejar_senal_salida(int sig) {
    (void)sig;
    solicitar_cierre_placa();
}

int main(int argc, char* argv[]) {
    if (argc < 2) return EXIT_FAILURE;

    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = manejar_senal_salida;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    
    t_contexto_placa ctx;
    inicializar_entorno_placa(&ctx, argv[1]);
    iniciar_consola_placa(&ctx);
    iniciar_servidor_placa(&ctx);
    detener_consola_placa();
    finalizar_entorno_placa(&ctx);
    
    return EXIT_SUCCESS;
}
