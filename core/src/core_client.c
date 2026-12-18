#include "core_client.h"
#include "core_handlers.h"
#include <signal.h>

static volatile sig_atomic_t core_ejecutando = 1;

void solicitar_cierre_core(void) {
    core_ejecutando = 0;
}

bool core_esta_ejecutando(void) {
    return core_ejecutando != 0;
}

void iniciar_ciclo_y_esperar_fin(t_contexto_core* ctx) {
    core_ejecutando = 1;
    log_info(ctx->logger, "Core listo y esperando dispatch del Planificador...");
    
    while (core_esta_ejecutando()) {
        int op_code = recibir_operacion(ctx->socket_planificador);
        if (op_code <= 0) {
            if (!core_esta_ejecutando()) {
                log_info(ctx->logger, "Cierre de Core solicitado por señal");
            } else {
                log_error(ctx->logger, "Planificador desconectado");
            }
            break;
        }

        switch (op_code) {
            case EJECUTAR_PROCESO:
                procesar_ejecutar_proceso(ctx, ctx->socket_planificador);
                break;
             case FIN_QUANTUM:
                // Llegó un FIN_QUANTUM tardío justo cuando el Job anterior ya había salido del Core.
                // Como enviar_codigo() solo manda el int de op_code (ya leído por recibir_operacion),
                // NO hay que llamar a recibir_buffer().
                log_debug(ctx->logger, "FIN_QUANTUM tardío ignorado fuera de ejecución.");
                break;
            case MENSAJE:
                procesar_mensaje_core(ctx, ctx->socket_planificador);
                break;
            default:
                log_warning(ctx->logger, "Operacion desconocida recibida del Planificador (%d)", op_code);
                break;
        }
    }
}
