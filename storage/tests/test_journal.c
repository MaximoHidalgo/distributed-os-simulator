#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/journal.h"
#include <cspecs/cspec.h>

#ifdef __INTELLISENSE__
    #undef context
    #define context(name) void cspec_context_##name()
    #undef describe
    #define describe(desc) 
    #undef before
    #define before 
    #undef after
    #define after 
    #undef it
    #define it(desc) 
    #undef end
    #define end 
#endif

typedef struct {
    int transacciones_reproducidas;
    char ultimo_tipo[64];
    char ultimos_datos[128];
} t_test_recovery_context;

static bool callback_recovery_test(const char* tipo, const char* datos, void* ctx_ptr) {
    t_test_recovery_context* ctx = (t_test_recovery_context*)ctx_ptr;
    ctx->transacciones_reproducidas++;
    strncpy(ctx->ultimo_tipo, tipo, sizeof(ctx->ultimo_tipo) - 1);
    strncpy(ctx->ultimos_datos, datos, sizeof(ctx->ultimos_datos) - 1);
    return true;
}

context(test_storage_journal) {
    describe("Pruebas de Transacciones y Recuperacion de Journal") {
        t_journal* j;
        t_log* log;
        const char* path_journal = "/tmp/test_storage_journal.log";

        before {
            unlink(path_journal);
            log = log_create("test_journal.log", "TEST_JRN", false, LOG_LEVEL_DEBUG);
            j = journal_inicializar(path_journal, 0, log);
        } end

        after {
            if (j != NULL) {
                journal_destruir(j);
            }
            unlink(path_journal);
            log_destroy(log);
            unlink("test_journal.log");
        } end

        it("iniciar_asiento genera IDs incrementales para cada transaccion") {
            uint32_t id1 = 0;
            uint32_t id2 = 0;

            bool ok1 = journal_iniciar_asiento(j, &id1);
            bool ok2 = journal_iniciar_asiento(j, &id2);

            should_bool(ok1) be truthy;
            should_bool(ok2) be truthy;
            should_long((long)id1) be equal to(1L);
            should_long((long)id2) be equal to(2L);
        } end

        it("flujo completo de transaccion: iniciar, modificar, commit y applied") {
            uint32_t id = 0;
            journal_iniciar_asiento(j, &id);

            bool mod = journal_agregar_modificacion(j, id, "CREAR_ARCHIVO", "datos.bin 128");
            should_bool(mod) be truthy;

            bool com = journal_commit(j, id);
            should_bool(com) be truthy;

            bool app = journal_applied(j, id);
            should_bool(app) be truthy;
        } end

        it("recuperacion de transacciones comprometidas que no llegaron a applied") {
            uint32_t id = 0;
            journal_iniciar_asiento(j, &id);
            journal_agregar_modificacion(j, id, "OP_WRITE", "bloque=5 valor=42");
            journal_commit(j, id);
            // NO llamamos a applied para simular un crash luego del commit

            journal_destruir(j);
            j = NULL;

            // Abrimos nuevamente el journal para iniciar el recovery
            t_journal* j_rec = journal_inicializar(path_journal, 0, log);
            t_test_recovery_context rec_ctx;
            memset(&rec_ctx, 0, sizeof(t_test_recovery_context));

            bool rec_ok = journal_recuperar(j_rec, callback_recovery_test, &rec_ctx);
            should_bool(rec_ok) be truthy;
            should_int(rec_ctx.transacciones_reproducidas) be equal to(1);
            should_string(rec_ctx.ultimo_tipo) be equal to("OP_WRITE");
            should_string(rec_ctx.ultimos_datos) be equal to("bloque=5 valor=42");

            journal_destruir(j_rec);
        } end

        it("funciones de journal con parametros NULL retornan false de forma segura") {
            uint32_t id = 0;
            should_bool(journal_iniciar_asiento(NULL, &id)) be falsey;
            should_bool(journal_iniciar_asiento(j, NULL)) be falsey;
            should_bool(journal_agregar_modificacion(NULL, 1, "T", "D")) be falsey;
            should_bool(journal_agregar_modificacion(j, 1, NULL, "D")) be falsey;
            should_bool(journal_agregar_modificacion(j, 1, "T", NULL)) be falsey;
            should_bool(journal_commit(NULL, 1)) be falsey;
            should_bool(journal_applied(NULL, 1)) be falsey;
            journal_destruir(NULL);
        } end

        it("recuperacion ignora transacciones que nunca llegaron a COMMIT") {
            uint32_t id = 0;
            journal_iniciar_asiento(j, &id);
            journal_agregar_modificacion(j, id, "OP_INCOMPLETA", "bloque=9 valor=0");
            // NO se hace commit, simula crash en medio de modificacion

            journal_destruir(j);
            j = NULL;

            t_journal* j_rec = journal_inicializar(path_journal, 0, log);
            t_test_recovery_context rec_ctx;
            memset(&rec_ctx, 0, sizeof(t_test_recovery_context));

            bool rec_ok = journal_recuperar(j_rec, callback_recovery_test, &rec_ctx);
            should_bool(rec_ok) be truthy;
            // No se debe reproducir porque no estaba commiteada
            should_int(rec_ctx.transacciones_reproducidas) be equal to(0);

            journal_destruir(j_rec);
        } end
    } end
}

