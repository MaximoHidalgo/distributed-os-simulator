#include "planificador_init.h"
#include "planificador_server.h"
#include "planificador_sched.h"
#include "planificador_syscalls.h"
#include "planificador_proceso_inicial.h"
#include <signal.h>
#include <string.h>

static void manejar_senal_salida(int sig) {
    (void)sig;
    solicitar_cierre_planificador();
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = manejar_senal_salida;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    t_contexto_planificador ctx = {0};
    prepararPlanificador(&ctx, argc, argv[1]);
    iniciarPlanificador(&ctx, argv[2]);
    finalizarPlanificador(&ctx);
    return EXIT_SUCCESS;
}
