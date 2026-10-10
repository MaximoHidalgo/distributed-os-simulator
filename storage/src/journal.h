#ifndef JOURNAL_H_
#define JOURNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include <commons/log.h>

typedef struct t_journal t_journal;

typedef bool (*journal_aplicar_callback)(
    const char* tipo,
    const char* datos,
    void* contexto
);

t_journal* journal_inicializar(
    const char* path,
    uint32_t retardo_commit,
    t_log* logger
);

void journal_destruir(
    t_journal* journal
);

bool journal_recuperar(
    t_journal* journal,
    journal_aplicar_callback callback,
    void* contexto
);

bool journal_iniciar_asiento(
    t_journal* journal,
    uint32_t* id_asiento
);

bool journal_agregar_modificacion(
    t_journal* journal,
    uint32_t id_asiento,
    const char* tipo,
    const char* datos
);

bool journal_commit(
    t_journal* journal,
    uint32_t id_asiento
);

bool journal_applied(
    t_journal* journal,
    uint32_t id_asiento
);

#endif