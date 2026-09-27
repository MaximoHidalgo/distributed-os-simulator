#include "journal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

struct t_journal {
    int fd;
    char* path;
    uint32_t retardo_commit;
    uint32_t proximo_id;
    t_log* logger;
};

typedef struct {
    uint32_t id;
    bool iniciado;
    bool commit;
    bool applied;
} t_estado_asiento;

static bool escribir_linea(
    t_journal* journal,
    const char* linea
) {
    if (journal == NULL || linea == NULL)
        return false;

    size_t longitud = strlen(linea);

    ssize_t escritos = write(
        journal->fd,
        linea,
        longitud
    );

    return escritos == (ssize_t) longitud;
}

static bool sincronizar_journal(t_journal* journal) {
    if (journal == NULL)
        return false;

    if (fsync(journal->fd) != 0)
        return false;

    if (journal->retardo_commit > 0)
        usleep(journal->retardo_commit * 1000);

    return true;
}

static uint32_t obtener_siguiente_id(
    t_journal* journal
) {
    uint32_t id = journal->proximo_id;

    journal->proximo_id++;

    if (journal->proximo_id == 0)
        journal->proximo_id = 1;

    return id;
}

static bool actualizar_estado_asiento(
    t_journal* journal,
    uint32_t id,
    bool commit,
    bool applied
) {
    if (journal == NULL)
        return false;

    FILE* archivo = fdopen(
        dup(journal->fd),
        "a"
    );

    if (archivo == NULL)
        return false;

    bool resultado = true;

    if (commit) {
        if (fprintf(
                archivo,
                "RECORD_COMMITED|%u\n",
                id
            ) < 0) {
            resultado = false;
        }
    }

    if (resultado && applied) {
        if (fprintf(
                archivo,
                "RECORD_APPLIED|%u\n",
                id
            ) < 0) {
            resultado = false;
        }
    }

    if (resultado) {
        if (fflush(archivo) != 0)
            resultado = false;
    }

    fclose(archivo);

    if (!resultado)
        return false;

    return sincronizar_journal(journal);
}

t_journal* journal_inicializar(
    const char* path,
    uint32_t retardo_commit,
    t_log* logger
) {
    if (path == NULL)
        return NULL;

    t_journal* journal = calloc(
        1,
        sizeof(t_journal)
    );

    if (journal == NULL)
        return NULL;

    journal->path = strdup(path);
    journal->retardo_commit = retardo_commit;
    journal->proximo_id = 1;
    journal->logger = logger;

    journal->fd = open(
        path,
        O_RDWR | O_CREAT | O_APPEND,
        0666
    );

    if (journal->fd == -1) {
        free(journal->path);
        free(journal);
        return NULL;
    }

    return journal;
}

void journal_destruir(t_journal* journal) {
    if (journal == NULL)
        return;

    if (journal->fd != -1)
        close(journal->fd);

    free(journal->path);
    free(journal);
}

bool journal_iniciar_asiento(
    t_journal* journal,
    uint32_t* id_asiento
) {
    if (journal == NULL || id_asiento == NULL)
        return false;

    uint32_t id = obtener_siguiente_id(journal);

    char linea[128];

    int cantidad = snprintf(
        linea,
        sizeof(linea),
        "RECORD_STARTED|%u\n",
        id
    );

    if (cantidad < 0 ||
        (size_t) cantidad >= sizeof(linea)) {
        return false;
    }

    if (!escribir_linea(journal, linea))
        return false;

    if (!sincronizar_journal(journal))
        return false;

    *id_asiento = id;

    if (journal->logger != NULL) {
        log_info(
            journal->logger,
            "## Asiento iniciado: %u",
            id
        );
    }

    return true;
}

bool journal_agregar_modificacion(
    t_journal* journal,
    uint32_t id_asiento,
    const char* tipo,
    const char* datos
) {
    if (journal == NULL ||
        tipo == NULL ||
        datos == NULL) {
        return false;
    }

    char* linea = NULL;

    int cantidad = asprintf(
        &linea,
        "%s|%u|%s\n",
        tipo,
        id_asiento,
        datos
    );

    if (cantidad < 0 || linea == NULL)
        return false;

    bool resultado = escribir_linea(
        journal,
        linea
    );

    free(linea);

    if (!resultado)
        return false;

    if (journal->logger != NULL) {
        log_info(
            journal->logger,
            "## Asiento: %u - Modificacion: %s",
            id_asiento,
            tipo
        );
    }

    return true;
}

bool journal_commit(
    t_journal* journal,
    uint32_t id_asiento
) {
    if (journal == NULL)
        return false;

    if (!actualizar_estado_asiento(
            journal,
            id_asiento,
            true,
            false
        )) {
        return false;
    }

    if (journal->logger != NULL) {
        log_info(
            journal->logger,
            "## Nueva marca en asiento: %u: - COMMIT",
            id_asiento
        );
    }

    return true;
}

bool journal_applied(
    t_journal* journal,
    uint32_t id_asiento
) {
    if (journal == NULL)
        return false;

    if (!actualizar_estado_asiento(
            journal,
            id_asiento,
            false,
            true
        )) {
        return false;
    }

    if (journal->logger != NULL) {
        log_info(
            journal->logger,
            "## Nueva marca en asiento: %u: - APPLIED",
            id_asiento
        );
    }

    return true;
}

static t_estado_asiento* buscar_estado(
    t_estado_asiento* estados,
    size_t cantidad,
    uint32_t id
) {
    for (size_t i = 0; i < cantidad; i++) {
        if (estados[i].id == id)
            return &estados[i];
    }

    return NULL;
}

static bool registrar_estado(
    t_estado_asiento** estados,
    size_t* cantidad,
    uint32_t id
) {
    t_estado_asiento* existente =
        buscar_estado(*estados, *cantidad, id);

    if (existente != NULL)
        return true;

    t_estado_asiento* nuevos = realloc(
        *estados,
        (*cantidad + 1) * sizeof(t_estado_asiento)
    );

    if (nuevos == NULL)
        return false;

    *estados = nuevos;

    (*estados)[*cantidad].id = id;
    (*estados)[*cantidad].iniciado = false;
    (*estados)[*cantidad].commit = false;
    (*estados)[*cantidad].applied = false;

    (*cantidad)++;

    return true;
}

static bool aplicar_asiento(
    t_journal* journal,
    uint32_t id,
    journal_aplicar_callback callback,
    void* contexto
) {
    FILE* archivo = fopen(
        journal->path,
        "r"
    );

    if (archivo == NULL)
        return false;

    char* linea = NULL;
    size_t capacidad = 0;
    bool resultado = true;

    while (getline(
        &linea,
        &capacidad,
        archivo
    ) != -1) {

        char* salto = strchr(linea, '\n');

        if (salto != NULL)
            *salto = '\0';

        char* separador = strchr(
            linea,
            '|'
        );

        if (separador == NULL)
            continue;

        *separador = '\0';

        const char* tipo = linea;
        char* resto = separador + 1;

        char* segundo = strchr(
            resto,
            '|'
        );

        if (segundo == NULL)
            continue;

        *segundo = '\0';

        uint32_t id_linea = (uint32_t) strtoul(
            resto,
            NULL,
            10
        );

        if (id_linea != id)
            continue;

        const char* datos = segundo + 1;

        if (strcmp(tipo, "OP_FAT") != 0 &&
            strcmp(tipo, "OP_DIR") != 0 &&
            strcmp(tipo, "OP_WRITE") != 0) {
            continue;
        }

        if (!callback(
                tipo,
                datos,
                contexto
            )) {
            resultado = false;
            break;
        }
    }

    free(linea);
    fclose(archivo);

    return resultado;
}

bool journal_recuperar(
    t_journal* journal,
    journal_aplicar_callback callback,
    void* contexto
) {
    if (journal == NULL || callback == NULL)
        return false;

    FILE* archivo = fopen(
        journal->path,
        "r"
    );

    if (archivo == NULL) {
        if (errno == ENOENT)
            return true;

        return false;
    }

    t_estado_asiento* estados = NULL;
    size_t cantidad_estados = 0;

    char* linea = NULL;
    size_t capacidad = 0;

    while (getline(
        &linea,
        &capacidad,
        archivo
    ) != -1) {

        char* salto = strchr(linea, '\n');

        if (salto != NULL)
            *salto = '\0';

        char* separador = strchr(
            linea,
            '|'
        );

        if (separador == NULL)
            continue;

        *separador = '\0';

        const char* tipo = linea;
        char* resto = separador + 1;

        uint32_t id = (uint32_t) strtoul(
            resto,
            NULL,
            10
        );

        if (!registrar_estado(
                &estados,
                &cantidad_estados,
                id
            )) {
            free(linea);
            fclose(archivo);
            free(estados);
            return false;
        }

        t_estado_asiento* estado =
            buscar_estado(
                estados,
                cantidad_estados,
                id
            );

        if (strcmp(tipo, "RECORD_STARTED") == 0) {
            estado->iniciado = true;
        } else if (strcmp(tipo, "RECORD_COMMITED") == 0) {
            estado->commit = true;
        } else if (strcmp(tipo, "RECORD_APPLIED") == 0) {
            estado->applied = true;
        }

        if (id >= journal->proximo_id)
            journal->proximo_id = id + 1;
    }

    free(linea);
    fclose(archivo);

    bool resultado = true;

    for (size_t i = 0; i < cantidad_estados; i++) {
        t_estado_asiento* estado = &estados[i];

        if (!estado->iniciado)
            continue;

        if (!estado->commit) {
            if (journal->logger != NULL) {
                log_info(
                    journal->logger,
                    "## Recuperación - Asiento: %u - DESCARTADO",
                    estado->id
                );
            }

            continue;
        }

        if (estado->applied)
            continue;

        if (!aplicar_asiento(
                journal,
                estado->id,
                callback,
                contexto
            )) {
            resultado = false;
            break;
        }

        if (!journal_applied(
                journal,
                estado->id
            )) {
            resultado = false;
            break;
        }

        if (journal->logger != NULL) {
            log_info(
                journal->logger,
                "## Recuperación - Asiento: %u - APLICADO",
                estado->id
            );
        }
    }

    free(estados);

    return resultado;
}