#include "storage_utils.h"

typedef struct {
    int socket_cliente;
    t_contexto_storage* ctx;
} t_hilo_cliente;

static void validar_y_cargar_configuracion(t_contexto_storage* ctx, char* config_path) {
    ctx->config = config_create(config_path);

    if (ctx->config == NULL) {
        printf("Error: No se encontro el archivo de configuracion.\n");
        exit(EXIT_FAILURE);
    }

    char* level_log = "INFO";

    if (config_has_property(ctx->config, "LOG_LEVEL"))
        level_log = config_get_string_value(ctx->config, "LOG_LEVEL");

    ctx->logger = log_create("STORAGE.log", "STORAGE", 1, log_level_from_string(level_log));

    if (ctx->logger == NULL) {
        config_destroy(ctx->config);
        printf("Error: No se pudo crear el logger.\n");
        exit(EXIT_FAILURE);
    }

    if (!config_has_property(ctx->config, "PUERTO_ESCUCHA") ||
        !config_has_property(ctx->config, "PATH_STORAGE") ||
        !config_has_property(ctx->config, "CANT_BLOQUES") ||
        !config_has_property(ctx->config, "TAM_BLOQUE") ||
        !config_has_property(ctx->config, "BLOQUES_DIRECTORIO")) {

        log_error(ctx->logger, "Error: Falta una propiedad obligatoria en la configuracion.");
        log_destroy(ctx->logger);
        config_destroy(ctx->config);
        exit(EXIT_FAILURE);
    }
}

void inicializar_entorno_storage(t_contexto_storage* ctx, char* config_path) {
    validar_y_cargar_configuracion(ctx, config_path);

    char* path_storage = config_get_string_value(ctx->config, "PATH_STORAGE");
    int cant_bloques = config_get_int_value(ctx->config, "CANT_BLOQUES");
    int tam_bloque = config_get_int_value(ctx->config, "TAM_BLOQUE");
    int bloques_directorio = config_get_int_value(ctx->config, "BLOQUES_DIRECTORIO");

    log_info(ctx->logger, "CANT_BLOQUES=%d", cant_bloques);
    log_info(ctx->logger, "TAM_BLOQUE=%d", tam_bloque);
    log_info(ctx->logger, "BLOQUES_DIRECTORIO=%d", bloques_directorio);

    char path_storage_dat[512];

    snprintf(path_storage_dat, sizeof(path_storage_dat), "%sstorage.dat", path_storage);

    ctx->filesystem = filesystem_inicializar(path_storage_dat, cant_bloques, tam_bloque, bloques_directorio);

    if (ctx->filesystem == NULL) {
        log_error(ctx->logger, "No se pudo inicializar el filesystem.");
        log_destroy(ctx->logger);
        config_destroy(ctx->config);
        exit(EXIT_FAILURE);
    }

    log_info(ctx->logger, "Filesystem inicializado correctamente.");
}

static void* atender_conexion(void* arg) {
    t_hilo_cliente* hilo_info = (t_hilo_cliente*)arg;
    int socket_cliente = hilo_info->socket_cliente;
    t_contexto_storage* ctx = hilo_info->ctx;

    free(hilo_info);

    int modulo_id;
    int id_opcional;

    if (!recibir_handshake(socket_cliente, &modulo_id, &id_opcional)) {
        log_error(ctx->logger, "## Error al recibir handshake");
        liberarSocket(socket_cliente);
        return NULL;
    }

    if (modulo_id != PLANIFICADOR) {
        enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
        log_error(ctx->logger, "## Handshake rechazado: modulo desconocido (%d)", modulo_id);
        liberarSocket(socket_cliente);
        return NULL;
    }

    enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
    log_info(ctx->logger, "## Módulo: PLANIFICADOR");

    while (1) {
        int op_code = recibir_operacion(socket_cliente);

        if (op_code == -1) {
            log_info(ctx->logger, "## Cliente desconectado");
            break;
        }

        switch (op_code) {
            case MENSAJE: {
                t_buffer* buffer = recibir_buffer(socket_cliente);

                if (buffer == NULL)
                    break;

                t_buffer_reader* reader = buffer_reader_create(buffer);
                char* mensaje = buffer_read_string(reader);

                log_info(ctx->logger, "PLANIFICADOR DICE: %s", mensaje);

                free(mensaje);
                buffer_reader_destroy(reader);
                buffer_destroy(buffer);

                t_buffer* buf_resp = buffer_create();
                buffer_add_string(buf_resp, "STORAGE OK");
                enviar_paquete(socket_cliente, MENSAJE, buf_resp);
                buffer_destroy(buf_resp);

                log_info(ctx->logger, "Mensaje enviado a Planificador");

                break;
            }

            default:
                log_warning(ctx->logger, "Operacion desconocida recibida: %d", op_code);
                break;
        }
    }

    liberarSocket(socket_cliente);
    return NULL;
}

void iniciar_servidor_storage(t_contexto_storage* ctx) {
    char* puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");

    ctx->socket_servidor = abrir_conexion(puerto_escucha);

    if (ctx->socket_servidor == -1) {
        log_error(ctx->logger, "No se pudo iniciar el servidor de Storage");
        exit(EXIT_FAILURE);
    }

    log_info(ctx->logger, "Servidor de Storage escuchando en puerto %s", puerto_escucha);

    while (1) {
        int socket_cliente = aceptar_pedidos(ctx->socket_servidor);

        if (socket_cliente == -1) {
            log_error(ctx->logger, "Error al aceptar conexion");
            continue;
        }

        t_hilo_cliente* hilo_info = malloc(sizeof(t_hilo_cliente));

        if (hilo_info == NULL) {
            log_error(ctx->logger, "No se pudo reservar memoria para la conexion");
            liberarSocket(socket_cliente);
            continue;
        }

        hilo_info->socket_cliente = socket_cliente;
        hilo_info->ctx = ctx;

        pthread_t hilo;

        if (pthread_create(&hilo, NULL, atender_conexion, hilo_info) != 0) {
            log_error(ctx->logger, "No se pudo crear el hilo para la conexion");
            free(hilo_info);
            liberarSocket(socket_cliente);
            continue;
        }

        pthread_detach(hilo);
    }
}