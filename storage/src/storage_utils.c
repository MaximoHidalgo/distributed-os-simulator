#include "storage_utils.h"

#include <signal.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static volatile sig_atomic_t storage_ejecutando = 1;

/* Los hilos cliente deben terminar antes de destruir el filesystem y el logger. */
static pthread_mutex_t mutex_hilos_cliente = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t condicion_hilos_cliente = PTHREAD_COND_INITIALIZER;
static size_t hilos_cliente_activos = 0;

typedef struct nodo_socket_cliente {
    int socket_cliente;
    struct nodo_socket_cliente* siguiente;
} t_nodo_socket_cliente;

static pthread_mutex_t mutex_sockets_cliente = PTHREAD_MUTEX_INITIALIZER;
static t_nodo_socket_cliente* sockets_cliente = NULL;

static bool registrar_socket_cliente(int socket_cliente) {
    t_nodo_socket_cliente* nodo = malloc(sizeof(t_nodo_socket_cliente));

    if (nodo == NULL)
        return false;

    nodo->socket_cliente = socket_cliente;

    pthread_mutex_lock(&mutex_sockets_cliente);
    nodo->siguiente = sockets_cliente;
    sockets_cliente = nodo;
    pthread_mutex_unlock(&mutex_sockets_cliente);

    return true;
}

static void cerrar_y_remover_socket_cliente(int socket_cliente) {
    pthread_mutex_lock(&mutex_sockets_cliente);

    t_nodo_socket_cliente** actual = &sockets_cliente;
    while (*actual != NULL && (*actual)->socket_cliente != socket_cliente)
        actual = &(*actual)->siguiente;

    if (*actual != NULL) {
        t_nodo_socket_cliente* eliminado = *actual;
        *actual = eliminado->siguiente;
        free(eliminado);
    }

    liberarSocket(socket_cliente);
    pthread_mutex_unlock(&mutex_sockets_cliente);
}

static void cerrar_sockets_cliente(void) {
    pthread_mutex_lock(&mutex_sockets_cliente);

    t_nodo_socket_cliente* actual = sockets_cliente;

    while (actual != NULL) {
        shutdown(actual->socket_cliente, SHUT_RDWR);
        actual = actual->siguiente;
    }

    pthread_mutex_unlock(&mutex_sockets_cliente);
}


static void registrar_fin_hilo_cliente(void) {
    pthread_mutex_lock(&mutex_hilos_cliente);
    if (hilos_cliente_activos > 0)
        hilos_cliente_activos--;
    if (hilos_cliente_activos == 0)
        pthread_cond_broadcast(&condicion_hilos_cliente);
    pthread_mutex_unlock(&mutex_hilos_cliente);
}

static void esperar_hilos_cliente(void) {
    pthread_mutex_lock(&mutex_hilos_cliente);
    while (hilos_cliente_activos > 0)
        pthread_cond_wait(&condicion_hilos_cliente, &mutex_hilos_cliente);
    pthread_mutex_unlock(&mutex_hilos_cliente);
}

void solicitar_cierre_storage(void) {
    storage_ejecutando = 0;
}

void finalizar_entorno_storage(t_contexto_storage* ctx) {
    if (ctx == NULL)
        return;

    if (ctx->socket_servidor != -1) {
        liberarSocket(ctx->socket_servidor);
        ctx->socket_servidor = -1;
    }

    if (ctx->filesystem != NULL) {
        filesystem_destruir(ctx->filesystem);
        ctx->filesystem = NULL;
    }

    if (ctx->journal != NULL) {
        journal_destruir(ctx->journal);
        ctx->journal = NULL;
    }

    if (ctx->logger != NULL) {
        log_destroy(ctx->logger);
        ctx->logger = NULL;
    }

    if (ctx->config != NULL) {
        config_destroy(ctx->config);
        ctx->config = NULL;
    }
}

typedef struct {
    t_contexto_storage* ctx;
    int socket_cliente;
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

    char* propiedades[] = {
        "PUERTO_ESCUCHA",
        "PATH_STORAGE",
        "CANT_BLOQUES",
        "TAM_BLOQUE",
        "BLOQUES_DIRECTORIO",
        "RETARDO_ACCESO_BLOQUE",
        "RETARDO_COMMIT"
    };

    for (size_t i = 0; i < sizeof(propiedades) / sizeof(propiedades[0]); i++) {
        if (!config_has_property(ctx->config, propiedades[i])) {
            log_error(ctx->logger, "Falta la clave %s en la configuracion.", propiedades[i]);
            exit(EXIT_FAILURE);
        }
    }
}

static void inicializar_filesystem(t_contexto_storage* ctx) {
    char* path_storage = config_get_string_value(ctx->config, "PATH_STORAGE");
    uint32_t cant_bloques = config_get_int_value(ctx->config, "CANT_BLOQUES");
    uint32_t tam_bloque = config_get_int_value(ctx->config, "TAM_BLOQUE");
    uint32_t bloques_directorio = config_get_int_value(ctx->config, "BLOQUES_DIRECTORIO");
    uint32_t retardo_acceso = config_get_int_value(ctx->config, "RETARDO_ACCESO_BLOQUE");
    uint32_t retardo_commit = config_get_int_value(ctx->config, "RETARDO_COMMIT");

    log_info(ctx->logger, "CANT_BLOQUES=%u", cant_bloques);
    log_info(ctx->logger, "TAM_BLOQUE=%u", tam_bloque);
    log_info(ctx->logger, "BLOQUES_DIRECTORIO=%u", bloques_directorio);

    char comando[512];
    snprintf(comando, sizeof(comando), "mkdir -p '%s'", path_storage);
    int ret = system(comando);
    if (ret != 0) {
        log_warning(ctx->logger, "No se pudo asegurar la creacion del directorio de Storage: %s", path_storage);
    }

    size_t len_path = strlen(path_storage);
    bool tiene_barra = len_path > 0 && path_storage[len_path - 1] == '/';
    const char* separador = tiene_barra ? "" : "/";

    size_t longitud_storage = len_path + strlen(separador) + strlen("storage.dat") + 1;
    size_t longitud_journal = len_path + strlen(separador) + strlen("journal.log") + 1;

    char* path_filesystem = malloc(longitud_storage);
    char* path_journal = malloc(longitud_journal);

    if (path_filesystem == NULL || path_journal == NULL) {
        free(path_filesystem);
        free(path_journal);
        log_error(ctx->logger, "No se pudo reservar memoria para los paths de Storage.");
        exit(EXIT_FAILURE);
    }

    snprintf(path_filesystem, longitud_storage, "%s%sstorage.dat", path_storage, separador);
    log_info(ctx->logger, "PATH FILE SYSTEM: %s", path_filesystem);
    snprintf(path_journal, longitud_journal, "%s%sjournal.log", path_storage, separador);

    ctx->journal = journal_inicializar(path_journal, retardo_commit, ctx->logger);
    free(path_journal);

    if (ctx->journal == NULL) {
        free(path_filesystem);
        log_error(ctx->logger, "No se pudo inicializar el Journal.");
        exit(EXIT_FAILURE);
    }

    ctx->filesystem = filesystem_inicializar(
        path_filesystem,
        cant_bloques,
        tam_bloque,
        bloques_directorio,
        retardo_acceso
    );

    free(path_filesystem);

    if (ctx->filesystem == NULL) {
        log_error(ctx->logger, "No se pudo inicializar el filesystem.");
        exit(EXIT_FAILURE);
    }

    filesystem_asignar_logger(ctx->filesystem, ctx->logger);
    filesystem_asignar_journal(ctx->filesystem, ctx->journal);

    if (!filesystem_recuperar_journal(ctx->filesystem)) {
        log_error(ctx->logger, "No se pudo recuperar el Journal.");
        exit(EXIT_FAILURE);
    }

    log_info(ctx->logger, "Filesystem inicializado correctamente.");
}

void inicializar_entorno_storage(t_contexto_storage* ctx, char* config_path) {
    memset(ctx, 0, sizeof(t_contexto_storage));
    ctx->socket_servidor = -1;

    validar_y_cargar_configuracion(ctx, config_path);
    inicializar_filesystem(ctx);
}

static void procesar_mensaje(t_contexto_storage* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    char* mensaje = buffer_read_string(reader);

    log_info(ctx->logger, "PLANIFICADOR DICE: %s", mensaje);

    t_buffer* respuesta = buffer_create();
    buffer_add_string(respuesta, "MENSAJE RECIBIDO");
    enviar_paquete(socket_cliente, MENSAJE, respuesta);
    buffer_destroy(respuesta);

    free(mensaje);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

static void procesar_guardar_checkpoint(t_contexto_storage* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    char* nombre = buffer_read_string(reader);
    int tamanio = buffer_read_int(reader);
    void* contenido = buffer_read(reader, tamanio);

    log_info(ctx->logger, "## Solicitud Guardar Checkpoint: %s", nombre);

    bool resultado = filesystem_guardar_checkpoint(
        ctx->filesystem,
        nombre,
        contenido,
        tamanio
    );

    t_buffer* respuesta = buffer_create();

    if (resultado) {
        log_info(ctx->logger, "## Guardado Checkpoint: %s - Tamaño: %d completada", nombre, tamanio);
    } else {
        t_filesystem_error err = filesystem_obtener_ultimo_error(ctx->filesystem);
        if (err == FILESYSTEM_ERROR_FAT) {
            log_info(ctx->logger, "## ERROR - Falta de espacio en FAT al intentar guardar: %s", nombre);
            buffer_add_string(respuesta, "Falta de espacio en FAT");
        } else if (err == FILESYSTEM_ERROR_DIRECTORIO) {
            log_info(ctx->logger, "## ERROR - Directorio lleno al intentar guardar: %s", nombre);
            buffer_add_string(respuesta, "Directorio lleno");
        } else {
            log_error(ctx->logger, "## ERROR - Error desconocido al intentar guardar: %s", nombre);
            buffer_add_string(respuesta, "Error interno en Storage");
        }
    }

    enviar_paquete(
        socket_cliente,
        resultado ? CHECKPOINT_OK : CHECKPOINT_ERROR,
        respuesta
    );
    buffer_destroy(respuesta);

    free(nombre);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

static void procesar_cargar_checkpoint(t_contexto_storage* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    char* nombre = buffer_read_string(reader);

    log_info(ctx->logger, "## Solicitud Cargar Checkpoint: %s", nombre);

    void* contenido = NULL;
    uint32_t tamanio = 0;

    bool resultado = filesystem_cargar_checkpoint(
        ctx->filesystem,
        nombre,
        &contenido,
        &tamanio
    );

    t_buffer* respuesta = buffer_create();

    if (resultado) {
        buffer_add_int(respuesta, tamanio);

        if (tamanio > 0)
            buffer_add(respuesta, contenido, tamanio);

        enviar_paquete(socket_cliente, CHECKPOINT_OK, respuesta);
        log_info(ctx->logger, "## Carga Checkpoint: %s - Tamaño: %u completada", nombre, tamanio);
    } else {
        buffer_add_string(respuesta, "Checkpoint inexistente");
        enviar_paquete(socket_cliente, CHECKPOINT_ERROR, respuesta);
    }
    buffer_destroy(respuesta);

    free(contenido);
    free(nombre);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

static void procesar_eliminar_checkpoint(t_contexto_storage* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer_reader* reader = buffer_reader_create(buffer);
    char* nombre = buffer_read_string(reader);

    log_info(ctx->logger, "## Solicitud Eliminacion Checkpoint: %s", nombre);

    uint32_t tamanio_previo = 0;
    (void)filesystem_obtener_tamanio_checkpoint(ctx->filesystem, nombre, &tamanio_previo);

    bool resultado = filesystem_eliminar_checkpoint(
        ctx->filesystem,
        nombre
    );

    t_buffer* respuesta = buffer_create();

    if (resultado) {
        log_info(ctx->logger, "## Eliminacion Checkpoint: %s - Tamaño: %u completada", nombre, tamanio_previo);
    } else {
        buffer_add_string(respuesta, "Checkpoint inexistente");
    }

    enviar_paquete(
        socket_cliente,
        resultado ? CHECKPOINT_OK : CHECKPOINT_ERROR,
        respuesta
    );
    buffer_destroy(respuesta);

    free(nombre);
    buffer_reader_destroy(reader);
    buffer_destroy(buffer);
}

static bool convertir_hex(const char* texto, void** contenido, uint32_t* tamanio) {
    size_t longitud = strlen(texto);

    if (longitud == 0 || longitud % 2 != 0 || longitud > 40)
        return false;

    *tamanio = longitud / 2;
    *contenido = malloc(*tamanio);

    if (*contenido == NULL)
        return false;

    for (uint32_t i = 0; i < *tamanio; i++) {
        unsigned int valor;

        if (sscanf(texto + i * 2, "%2X", &valor) != 1) {
            free(*contenido);
            *contenido = NULL;
            *tamanio = 0;
            return false;
        }

        ((unsigned char*) *contenido)[i] = (unsigned char) valor;
    }

    return true;
}

static void ejecutar_cat(t_contexto_storage* ctx, char* nombre, uint32_t cantidad) {
    void* contenido = NULL;
    uint32_t tamanio = 0;

    if (!filesystem_cargar_checkpoint(ctx->filesystem, nombre, &contenido, &tamanio)) {
        printf("Checkpoint inexistente.\n");
        return;
    }

    if (cantidad > tamanio)
        cantidad = tamanio;

    printf("Contenido: ");

    for (uint32_t i = 0; i < cantidad; i++)
        printf("%02X", ((unsigned char*) contenido)[i]);

    printf("\n");
    free(contenido);
}

static void procesar_comando_storage(t_contexto_storage* ctx, char* linea) {
    char* comando = strtok(linea, " \t\r\n");

    if (comando == NULL)
        return;

    if (strcmp(comando, "INFO") == 0) {
        filesystem_info(ctx->filesystem);
    } else if (strcmp(comando, "LS") == 0) {
        filesystem_ls(ctx->filesystem);
    } else if (strcmp(comando, "CAT") == 0) {
        char* nombre = strtok(NULL, " \t\r\n");
        char* cantidad = strtok(NULL, " \t\r\n");

        if (nombre == NULL || cantidad == NULL) {
            printf("Uso: CAT <CheckpointName> <cantBytes>\n");
            return;
        }

        ejecutar_cat(ctx, nombre, strtoul(cantidad, NULL, 10));
    } else if (strcmp(comando, "WRITE") == 0) {
        char* nombre = strtok(NULL, " \t\r\n");
        char* hex = strtok(NULL, " \t\r\n");

        if (nombre == NULL || hex == NULL) {
            printf("Uso: WRITE <CheckpointName> <hexaContent>\n");
            return;
        }

        void* contenido = NULL;
        uint32_t tamanio = 0;

        if (!convertir_hex(hex, &contenido, &tamanio)) {
            printf("Contenido hexadecimal invalido. Maximo: 20 bytes.\n");
            return;
        }

        if (filesystem_guardar_checkpoint(ctx->filesystem, nombre, contenido, tamanio))
            printf("Checkpoint guardado.\n");
        else
            printf("No se pudo guardar el checkpoint.\n");

        free(contenido);
    } else if (strcmp(comando, "RM") == 0) {
        char* nombre = strtok(NULL, " \t\r\n");

        if (nombre == NULL) {
            printf("Uso: RM <CheckpointName>\n");
            return;
        }

        if (filesystem_eliminar_checkpoint(ctx->filesystem, nombre))
            printf("Checkpoint eliminado.\n");
        else
            printf("No se pudo eliminar el checkpoint.\n");
    } else if (strcmp(comando, "EXIT") == 0) {
        solicitar_cierre_storage();
    } else {
        printf("Comando desconocido.\n");
    }
}

static void* consola_storage(void* arg) {
    t_contexto_storage* ctx = arg;
    char linea[512];
    size_t longitud = 0;

    printf("Storage Console\n");
    printf("Comandos: INFO | LS | CAT <Checkpoint> <cantBytes> | WRITE <Checkpoint> <hex> | RM <Checkpoint> | EXIT\n");
    fflush(stdout);

    while (storage_ejecutando) {
        struct pollfd descriptor = {
            .fd = STDIN_FILENO,
            .events = POLLIN
        };

        int listo = poll(&descriptor, 1, 500);

        if (listo <= 0)
            continue;

        char caracter;
        ssize_t recibidos = read(STDIN_FILENO, &caracter, 1);

        if (recibidos <= 0)
            break;

        if (caracter == '\n' || caracter == '\r') {
            linea[longitud] = '\0';
            procesar_comando_storage(ctx, linea);
            fflush(stdout);
            longitud = 0;

            if (!storage_ejecutando)
                break;
        } else if (longitud < sizeof(linea) - 1) {
            linea[longitud++] = caracter;
        }
    }

    return NULL;
}

static void* atender_cliente(void* arg) {
    t_hilo_cliente* hilo_info = arg;
    t_contexto_storage* ctx = hilo_info->ctx;
    int socket_cliente = hilo_info->socket_cliente;

    free(hilo_info);

    int modulo_id = -1;
    int modulo_numero = -1;

    if (!recibir_handshake(socket_cliente, &modulo_id, &modulo_numero)) {
        log_error(ctx->logger, "Error al recibir handshake.");
        goto finalizar;
    }

    log_info(ctx->logger, "Modulo recibido: %d, identificador: %d", modulo_id, modulo_numero);

    if (modulo_id != PLANIFICADOR) {
        enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
        log_error(ctx->logger, "Handshake rechazado: modulo inesperado.");
        goto finalizar;
    }

    enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
    log_info(ctx->logger, "## Módulo: PLANIFICADOR");

    while (1) {
        int op_code = recibir_operacion(socket_cliente);

        if (op_code <= 0) {
            log_info(ctx->logger, "## Desconexion de PLANIFICADOR");
            break;
        }

        switch (op_code) {
            case MENSAJE:
                procesar_mensaje(ctx, socket_cliente);
                break;

            case GUARDAR_CHECKPOINT:
                procesar_guardar_checkpoint(ctx, socket_cliente);
                break;

            case CARGAR_CHECKPOINT:
                procesar_cargar_checkpoint(ctx, socket_cliente);
                break;

            case ELIMINAR_CHECKPOINT:
                procesar_eliminar_checkpoint(ctx, socket_cliente);
                break;

            default:
                log_warning(ctx->logger, "Operacion desconocida: %d", op_code);
                break;
        }
    }

finalizar:
    cerrar_y_remover_socket_cliente(socket_cliente);
    registrar_fin_hilo_cliente();
    return NULL;
}

void iniciar_servidor_storage(t_contexto_storage* ctx) {
    /* No iniciar el servidor si ya se solicito el cierre. */
    if (!storage_ejecutando)
        return;

    char* puerto_escucha = config_get_string_value(ctx->config, "PUERTO_ESCUCHA");

    ctx->socket_servidor = abrir_conexion(puerto_escucha);

    if (ctx->socket_servidor == -1) {
        log_error(ctx->logger, "Fallo al iniciar servidor de Storage.");
        return;
    }

    pthread_t hilo_consola;
    bool consola_creada = (pthread_create(&hilo_consola, NULL, consola_storage, ctx) == 0);

    log_info(ctx->logger, "Servidor de Storage escuchando en puerto %s", puerto_escucha);

    /*
     * No reiniciar storage_ejecutando aqui: una señal podria haber solicitado
     * el cierre antes de entrar a esta funcion.
     */
    while (storage_ejecutando) {
        /*
         * poll evita quedar bloqueado indefinidamente en accept si la señal
         * llega justo antes de que el servidor entre a esperar una conexión.
         */
        struct pollfd descriptor = {
            .fd = ctx->socket_servidor,
            .events = POLLIN
        };

        int listo = poll(&descriptor, 1, 500);

        if (listo == 0)
            continue;

        if (listo < 0) {
            if (!storage_ejecutando)
                break;
            continue;
        }

        int socket_cliente = aceptar_pedidos(ctx->socket_servidor);

        if (socket_cliente == -1) {
            if (!storage_ejecutando)
                break;
            continue;
        }

        t_hilo_cliente* hilo_info = malloc(sizeof(t_hilo_cliente));

        if (hilo_info == NULL) {
            liberarSocket(socket_cliente);
            continue;
        }

        hilo_info->ctx = ctx;
        hilo_info->socket_cliente = socket_cliente;

        if (!registrar_socket_cliente(socket_cliente)) {
            liberarSocket(socket_cliente);
            free(hilo_info);
            continue;
        }

        pthread_t hilo;

        pthread_mutex_lock(&mutex_hilos_cliente);
        hilos_cliente_activos++;
        pthread_mutex_unlock(&mutex_hilos_cliente);

        if (pthread_create(&hilo, NULL, atender_cliente, hilo_info) != 0) {
            pthread_mutex_lock(&mutex_hilos_cliente);
            hilos_cliente_activos--;
            if (hilos_cliente_activos == 0)
                pthread_cond_broadcast(&condicion_hilos_cliente);
            pthread_mutex_unlock(&mutex_hilos_cliente);

            free(hilo_info);
            cerrar_y_remover_socket_cliente(socket_cliente);
            continue;
        }

        pthread_detach(hilo);
    }

    if (consola_creada) {
        pthread_join(hilo_consola, NULL);
    }

    /* Evita destruir recursos que todavia usan los hilos de clientes. */
    liberarSocket(ctx->socket_servidor);
    ctx->socket_servidor = -1;
    cerrar_sockets_cliente();
    esperar_hilos_cliente();
}
