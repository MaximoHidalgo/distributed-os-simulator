#include "core_client.h"
#include "core_handlers.h"

void iniciar_ciclo_y_esperar_fin(t_contexto_core* ctx) {
    log_info(ctx->logger, "Core listo y esperando dispatch del Planificador...");
    
    while (1) {
        int op_code = recibir_operacion(ctx->socket_planificador);
        if (op_code <= 0) {
            log_error(ctx->logger, "Planificador desconectado");
            break;
        }

        switch (op_code) {
            case EJECUTAR_PROCESO:
                procesar_ejecutar_proceso(ctx, ctx->socket_planificador);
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
