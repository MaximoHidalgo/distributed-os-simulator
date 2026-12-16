#include "placa_consola.h"
#include "placa_paginacion.h"
#include <readline/readline.h>
#include <readline/history.h>
#include <commons/string.h>

static void imprimir_job_stats(char* key, void* value) {
    t_tabla_pagina* tp = (t_tabla_pagina*)value;
    int id = atoi(key);
    int paginas_totales = list_size(tp->paginas);
    int paginas_residentes = 0;

    for (int i=0; i<paginas_totales; i++) {
        t_pagina* p = list_get(tp->paginas, i);
        if (p->presente) paginas_residentes++;
    }

    printf("Job ID: %d | Paginas Residentes: %d | Paginas Totales: %d\n", id, paginas_residentes, paginas_totales);
}

static void* hilo_consola_placa(void* arg) {
    t_contexto_placa* ctx = (t_contexto_placa*)arg;

    while (1) {
        char* linea = readline("> ");
        if (linea == NULL) break;

        string_trim(&linea);
        if (string_is_empty(linea)) {
            free(linea);
            continue;
        }
        add_history(linea);

        if (string_equals_ignore_case(linea, "INFO")) {
            pthread_mutex_lock(&ctx->m_paginacion);
            int frames_totales = ctx->tam_memoria / ctx->tam_pagina;
            int bloques_totales = ctx->tam_offload / ctx->tam_pagina;
            int frames_libres = 0;
            int offload_libres = 0;
            int frames_lockeados = 0;

            for (int i=0; i<frames_totales; i++) {
                if (!bitarray_test_bit(ctx->frames_libres, i)) frames_libres++;
            }
            for (int i=0; i<bloques_totales; i++) {
                if (!bitarray_test_bit(ctx->offload_libres, i)) offload_libres++;
            }

            for (int i=0; i<frames_totales; i++) {
                if (ctx->paginas_en_ram[i] != NULL) {
                    t_pagina* pag = (t_pagina*)ctx->paginas_en_ram[i];
                    if (pag->lockeado) frames_lockeados++;
                }
            }

            int frames_ocupados = frames_totales - frames_libres;
            int offload_ocupados = bloques_totales - offload_libres;
            float mem_pct = frames_totales > 0 ? ((float)frames_ocupados / frames_totales * 100.0f) : 0;
            float off_pct = bloques_totales > 0 ? ((float)offload_ocupados / bloques_totales * 100.0f) : 0;

            int cant_jobs = dictionary_size(ctx->tablas_paginas);
            pthread_mutex_unlock(&ctx->m_paginacion);

            printf("\n--- INFO PLACA ---\n");
            printf("Memoria RAM Ocupada: %.2f%% (%d/%d frames)\n", mem_pct, frames_ocupados, frames_totales);
            printf("Frames Libres: %d | Lockeados: %d | Totales: %d\n", frames_libres, frames_lockeados, frames_totales);
            printf("Offload Ocupado: %.2f%% (%d/%d bloques)\n", off_pct, offload_ocupados, bloques_totales);
            printf("Cantidad de Jobs actuales: %d\n", cant_jobs);
            printf("------------------\n\n");
            fflush(stdout);

        } else if (string_equals_ignore_case(linea, "TLS")) {
            printf("\n--- TLS (Jobs Actuales) ---\n");
            pthread_mutex_lock(&ctx->m_paginacion);
            dictionary_iterator(ctx->tablas_paginas, imprimir_job_stats);
            pthread_mutex_unlock(&ctx->m_paginacion);
            printf("---------------------------\n\n");
            fflush(stdout);
        } else {
            printf("Comando no reconocido. Use INFO o TLS.\n");
            fflush(stdout);
        }

        free(linea);
    }
    return NULL;
}

static pthread_t g_hilo_consola_placa;
static bool g_consola_placa_activa = false;

void iniciar_consola_placa(t_contexto_placa* ctx) {
    rl_catch_signals = 0;
    if (pthread_create(&g_hilo_consola_placa, NULL, hilo_consola_placa, ctx) == 0) {
        g_consola_placa_activa = true;
    }
}

void detener_consola_placa(void) {
    if (g_consola_placa_activa) {
        pthread_cancel(g_hilo_consola_placa);
        pthread_join(g_hilo_consola_placa, NULL);
        g_consola_placa_activa = false;
        rl_cleanup_after_signal();
    }
    rl_clear_history();
}
