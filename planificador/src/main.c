#include "planificador_init.h"
#include "planificador_server.h"
#include "planificador_sched.h"
#include "planificador_syscalls.h"
#include "planificador_proceso_inicial.h"
#include <signal.h>

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    t_contexto_planificador ctx = {0};
    prepararPlanificador(&ctx, argc, argv[1]);
    iniciarPlanificador(&ctx, argv[2]);
    return EXIT_SUCCESS;
}
