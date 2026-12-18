#include "estructuras_core.h"
#include <utils/sockets/sockets.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include "core_init.h"
#include "core_client.h"

static void manejar_senal_salida(int sig) {
    (void)sig;
    solicitar_cierre_core();
}

int main(int argc, char* argv[]) {
    if (argc < 3) return EXIT_FAILURE;

    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = manejar_senal_salida;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; // Sin SA_RESTART para interrumpir recv() limpiamente
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    
    t_contexto_core ctx;
    inicializar_entorno_core(&ctx, argv[1], atoi(argv[2]));
    conectar_con_servidores_core(&ctx);
    iniciar_ciclo_y_esperar_fin(&ctx);
    finalizar_entorno_core(&ctx);
    
    return EXIT_SUCCESS;
}
