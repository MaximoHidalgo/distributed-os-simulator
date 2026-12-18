#include "placa_paginacion.h"
#include "placa_offload.h"
#include <math.h>
#include <string.h>

static void inicializar_memoria_ram(t_contexto_placa* ctx, int* frames_totales) {
    ctx->memoria_principal = malloc(ctx->tam_memoria);
    if (!ctx->memoria_principal) {
        log_error(ctx->logger, "Fallo al reservar Memoria Principal");
        exit(EXIT_FAILURE);
    }
    memset(ctx->memoria_principal, 0, ctx->tam_memoria);

    *frames_totales = ctx->tam_memoria / ctx->tam_pagina;
    int bytes_bitarray_mem = (int)ceil((double)(*frames_totales) / 8.0);
    ctx->bitarray_mem_raw = malloc(bytes_bitarray_mem);
    memset(ctx->bitarray_mem_raw, 0, bytes_bitarray_mem); 
    ctx->frames_libres = bitarray_create_with_mode(ctx->bitarray_mem_raw, bytes_bitarray_mem, LSB_FIRST);
    
    ctx->paginas_en_ram = malloc(sizeof(void*) * (*frames_totales));
    for(int i = 0; i < *frames_totales; i++) {
        ctx->paginas_en_ram[i] = NULL;
    }
    ctx->puntero_clock = 0;
}

static void inicializar_offload_paginacion(t_contexto_placa* ctx, int* bloques_totales) {
    *bloques_totales = ctx->tam_offload / ctx->tam_pagina;
    int bytes_bitarray_off = (int)ceil((double)(*bloques_totales) / 8.0);
    ctx->bitarray_off_raw = malloc(bytes_bitarray_off);
    memset(ctx->bitarray_off_raw, 0, bytes_bitarray_off);
    ctx->offload_libres = bitarray_create_with_mode(ctx->bitarray_off_raw, bytes_bitarray_off, LSB_FIRST);
}

void inicializar_paginacion(t_contexto_placa* ctx) {
    pthread_mutex_init(&ctx->m_paginacion, NULL);
    pthread_mutex_init(&ctx->m_memoria_ram, NULL);

    int frames_totales = 0;
    int bloques_totales = 0;

    inicializar_memoria_ram(ctx, &frames_totales);
    inicializar_offload_paginacion(ctx, &bloques_totales);

    ctx->tablas_paginas = dictionary_create();

    log_info(ctx->logger, "Paginacion inicializada. Marcos RAM: %d | Bloques Offload: %d", frames_totales, bloques_totales);
}

static void destruir_tabla_paginas(void* tp_ptr) {
    t_tabla_pagina* tp = (t_tabla_pagina*)tp_ptr;
    if (tp->paginas) list_destroy_and_destroy_elements(tp->paginas, free);
    if (tp->asignaciones) dictionary_destroy_and_destroy_elements(tp->asignaciones, free);
    free(tp);
}

void limpiar_paginacion(t_contexto_placa* ctx) {
    if (ctx->memoria_principal) free(ctx->memoria_principal);
    
    if (ctx->frames_libres) bitarray_destroy(ctx->frames_libres);
    if (ctx->bitarray_mem_raw) free(ctx->bitarray_mem_raw);

    if (ctx->offload_libres) bitarray_destroy(ctx->offload_libres);
    if (ctx->bitarray_off_raw) free(ctx->bitarray_off_raw);
    
    if (ctx->paginas_en_ram) free(ctx->paginas_en_ram);

    if (ctx->tablas_paginas) dictionary_destroy_and_destroy_elements(ctx->tablas_paginas, destruir_tabla_paginas);

    pthread_mutex_destroy(&ctx->m_paginacion);
    pthread_mutex_destroy(&ctx->m_memoria_ram);
}

#include <sys/time.h>

long obtener_tiempo_actual(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000000L) + tv.tv_usec;
}

int buscar_marco_libre(t_contexto_placa* ctx) {
    int frames_totales = ctx->tam_memoria / ctx->tam_pagina;
    for(int i = 0; i < frames_totales; i++) {
        if(!bitarray_test_bit(ctx->frames_libres, i)) {
            bitarray_set_bit(ctx->frames_libres, i);
            return i;
        }
    }
    return -1;
}

int buscar_bloque_offload_libre(t_contexto_placa* ctx) {
    int bloques_totales = ctx->tam_offload / ctx->tam_pagina;
    for(int i = 0; i < bloques_totales; i++) {
        if(!bitarray_test_bit(ctx->offload_libres, i)) {
            bitarray_set_bit(ctx->offload_libres, i);
            return i;
        }
    }
    return -1;
}

static t_pagina* elegir_victima_lru(t_contexto_placa* ctx, int frames_totales) {
    long min_tiempo = -1;
    t_pagina* victima = NULL;
    for(int i = 0; i < frames_totales; i++) {
        t_pagina* pag = (t_pagina*)ctx->paginas_en_ram[i];
        if (pag != NULL && !pag->lockeado) {
            if (min_tiempo == -1 || pag->tiempo_carga < min_tiempo) {
                min_tiempo = pag->tiempo_carga;
                victima = pag;
            }
        }
    }
    return victima;
}

static t_pagina* elegir_victima_clock_m(t_contexto_placa* ctx, int frames_totales) {
    t_pagina* victima = NULL;
    for (int vueltas = 0; vueltas < 2 && victima == NULL; vueltas++) {
        int puntero_inicial = ctx->puntero_clock;
        do {
            t_pagina* pag = (t_pagina*)ctx->paginas_en_ram[ctx->puntero_clock];
            if (pag != NULL && !pag->lockeado && !pag->uso && !pag->modificado) {
                victima = pag;
                break;
            }
            ctx->puntero_clock = (ctx->puntero_clock + 1) % frames_totales;
        } while(ctx->puntero_clock != puntero_inicial);
        
        if (victima != NULL) break;
        
        puntero_inicial = ctx->puntero_clock;
        do {
            t_pagina* pag = (t_pagina*)ctx->paginas_en_ram[ctx->puntero_clock];
            if (pag != NULL && !pag->lockeado) {
                if (!pag->uso && pag->modificado) {
                    victima = pag;
                    break;
                }
                pag->uso = false;
            }
            ctx->puntero_clock = (ctx->puntero_clock + 1) % frames_totales;
        } while(ctx->puntero_clock != puntero_inicial);
    }
    
    if (victima != NULL) {
        ctx->puntero_clock = (victima->frame + 1) % frames_totales;
    }
    return victima;
}

t_pagina* elegir_victima_reemplazo(t_contexto_placa* ctx) {
    int frames_totales = ctx->tam_memoria / ctx->tam_pagina;
    if (strcasecmp(ctx->algoritmo_reemplazo, "LRU") == 0) {
        return elegir_victima_lru(ctx, frames_totales);
    } else {
        return elegir_victima_clock_m(ctx, frames_totales);
    }
}

int obtener_marco_de_pagina(t_contexto_placa* ctx, int pid, int nro_pagina) {
    pthread_mutex_lock(&ctx->m_paginacion);
    char key_pid[10];
    sprintf(key_pid, "%d", pid);
    t_tabla_pagina* tp = dictionary_get(ctx->tablas_paginas, key_pid);
    if (!tp) {
        pthread_mutex_unlock(&ctx->m_paginacion);
        return -1;
    }
    
    // Buscar pagina
    for(int i = 0; i < list_size(tp->paginas); i++) {
        t_pagina* pag = list_get(tp->paginas, i);
        if (pag->nro_pagina == nro_pagina) {
            if (pag->presente) {
                pag->uso = true; // Actualizar bit de uso
                pag->tiempo_carga = obtener_tiempo_actual(); // Actualizar último uso para LRU
                pag->lockeado = true; // Lockear página hasta deslockeo del Core/Planificador
                pthread_mutex_unlock(&ctx->m_paginacion);
                return pag->frame;
            }
            pthread_mutex_unlock(&ctx->m_paginacion);
            return -1;
        }
    }
    pthread_mutex_unlock(&ctx->m_paginacion);
    return -1;
}

static t_pagina* buscar_o_crear_pagina(t_contexto_placa* ctx, int pid, int nro_pagina) {
    char key_pid[10];
    sprintf(key_pid, "%d", pid);
    t_tabla_pagina* tp = dictionary_get(ctx->tablas_paginas, key_pid);
    if (!tp) {
        tp = malloc(sizeof(t_tabla_pagina));
        tp->paginas = list_create();
        tp->asignaciones = dictionary_create();
        dictionary_put(ctx->tablas_paginas, key_pid, tp);
    }
    
    t_pagina* pag = NULL;
    for(int i = 0; i < list_size(tp->paginas); i++) {
        t_pagina* p = list_get(tp->paginas, i);
        if (p->nro_pagina == nro_pagina) {
            pag = p;
            break;
        }
    }
    
    if (!pag) {
        pag = malloc(sizeof(t_pagina));
        pag->pid = pid;
        pag->nro_pagina = nro_pagina;
        pag->presente = false;
        int bloque = buscar_bloque_offload_libre(ctx);
        if (bloque == -1) {
            log_error(ctx->logger, "OUT OF MEMORY: Archivo de Offload Lleno. No se pueden alojar mas paginas.");
            free(pag);
            return NULL;
        }
        pag->bloque_offload = bloque;
        pag->lockeado = false;
        list_add(tp->paginas, pag);
    }
    return pag;
}

static bool reemplazar_pagina_en_ram(t_contexto_placa* ctx, int pid, int nro_pagina, int* frame_libre) {
    t_pagina* victima = elegir_victima_reemplazo(ctx);
    if (victima == NULL) {
        log_error(ctx->logger, "No hay paginas deslockeadas disponibles para reemplazo (PID %d Pagina %d)", pid, nro_pagina);
        return false;
    }
    log_info(ctx->logger, "## Reemplazo - Marco: %d - JID Víctima: %d - Página Víctima: %d",
             victima->frame, victima->pid, victima->nro_pagina);
    
    if (victima->modificado) {
        usleep(ctx->retardo_offload * 1000); 
        pthread_mutex_lock(&ctx->m_memoria_ram);
        void* ram_src = ctx->memoria_principal + (victima->frame * ctx->tam_pagina);
        escribir_bloque_offload(ctx, victima->bloque_offload, ram_src);
        pthread_mutex_unlock(&ctx->m_memoria_ram);
        log_info(ctx->logger, "## JID: %d - Bajada al Offload - Página: %d", victima->pid, victima->nro_pagina);
    }
    
    int frame_victima = victima->frame;
    ctx->paginas_en_ram[frame_victima] = NULL;
    victima->presente = false;
    victima->frame = -1;
    victima->uso = false;
    victima->modificado = false;
    
    *frame_libre = frame_victima;
    return true;
}

void resolver_page_fault(t_contexto_placa* ctx, int pid, int nro_pagina) {
    pthread_mutex_lock(&ctx->m_paginacion);
    t_pagina* pag = buscar_o_crear_pagina(ctx, pid, nro_pagina);
    if (pag == NULL) {
        pthread_mutex_unlock(&ctx->m_paginacion);
        return;
    }
    if (pag->presente) {
        pag->uso = true;
        pag->tiempo_carga = obtener_tiempo_actual();
        log_warning(ctx->logger, "## JID: %d - Page Fault ignorado: Página %d ya presente en Marco %d",
                    pid, nro_pagina, pag->frame);
        pthread_mutex_unlock(&ctx->m_paginacion);
        return;
    }
    
    int frame_libre = buscar_marco_libre(ctx);
    if (frame_libre == -1) {
        if (!reemplazar_pagina_en_ram(ctx, pid, nro_pagina, &frame_libre)) {
            pthread_mutex_unlock(&ctx->m_paginacion);
            return;
        }
    } else {
        log_debug(ctx->logger, "RAM NO LLENA - Asignando marco libre %d a PID %d Pag %d", frame_libre, pid, nro_pagina);
    }
    
    usleep(ctx->retardo_offload * 1000); 
    pthread_mutex_lock(&ctx->m_memoria_ram);
    void* ram_dest = ctx->memoria_principal + (frame_libre * ctx->tam_pagina);
    leer_bloque_offload(ctx, pag->bloque_offload, ram_dest);
    pthread_mutex_unlock(&ctx->m_memoria_ram);
    
    pag->frame = frame_libre;
    pag->presente = true;
    pag->uso = true;
    pag->modificado = false;
    pag->tiempo_carga = obtener_tiempo_actual();
    
    ctx->paginas_en_ram[frame_libre] = pag;
    log_info(ctx->logger, "## JID: %d - Subida a Memoria - Página: %d - Marco: %d", pid, nro_pagina, frame_libre);
    pthread_mutex_unlock(&ctx->m_paginacion);
}

void crear_job_en_memoria(t_contexto_placa* ctx, int pid) {
    pthread_mutex_lock(&ctx->m_paginacion);
    t_tabla_pagina* tabla = malloc(sizeof(t_tabla_pagina));
    tabla->paginas = list_create();
    tabla->asignaciones = dictionary_create();
    
    char key_pid[10];
    sprintf(key_pid, "%d", pid);
    dictionary_put(ctx->tablas_paginas, key_pid, tabla);
    log_info(ctx->logger, "## JID: %d - Job Creado", pid);
    pthread_mutex_unlock(&ctx->m_paginacion);
}

static int contar_bloques_libres_offload(t_contexto_placa* ctx, int max_bit) {
    int bloques_libres = 0;
    for (int i=0; i < max_bit; i++) {
        if (!bitarray_test_bit(ctx->offload_libres, i)) bloques_libres++;
    }
    return bloques_libres;
}

static void asignar_paginas_en_offload(t_contexto_placa* ctx, t_tabla_pagina* tabla, int pid, int start_page, int paginas_necesarias, int max_bit) {
    void* bloque_cero = calloc(1, ctx->tam_pagina);
    for (int i = 0; i < paginas_necesarias; i++) {
        t_pagina* pag = malloc(sizeof(t_pagina));
        pag->frame = -1;
        pag->bloque_offload = -1;
        pag->presente = false;
        pag->modificado = false;
        pag->uso = false;
        pag->lockeado = false;
        pag->pid = pid;
        pag->nro_pagina = start_page + i;
        
        for (int j=0; j < max_bit; j++) {
            if (!bitarray_test_bit(ctx->offload_libres, j)) {
                bitarray_set_bit(ctx->offload_libres, j);
                pag->bloque_offload = j;
                if (bloque_cero != NULL && ctx->archivo_offload != NULL) {
                    escribir_bloque_offload(ctx, j, bloque_cero);
                }
                break;
            }
        }
        
        list_add(tabla->paginas, pag);
    }
    free(bloque_cero);
}

int asignar_espacio(t_contexto_placa* ctx, int pid, int tamanio) {
    pthread_mutex_lock(&ctx->m_paginacion);
    char key_pid[10];
    sprintf(key_pid, "%d", pid);
    t_tabla_pagina* tabla = dictionary_get(ctx->tablas_paginas, key_pid);
    if (!tabla) {
        pthread_mutex_unlock(&ctx->m_paginacion);
        return -1;
    }
    
    int paginas_necesarias = (int)ceil((double)tamanio / ctx->tam_pagina);
    int max_bit = bitarray_get_max_bit(ctx->offload_libres);
    int bloques_libres = contar_bloques_libres_offload(ctx, max_bit);
    
    if (bloques_libres < paginas_necesarias) {
        pthread_mutex_unlock(&ctx->m_paginacion);
        return -1;
    }
    
    int start_page = list_size(tabla->paginas);
    int dir_logica = start_page * ctx->tam_pagina;
    
    asignar_paginas_en_offload(ctx, tabla, pid, start_page, paginas_necesarias, max_bit);
    
    char key_dir[20];
    sprintf(key_dir, "%d", dir_logica);
    int* ptr_tam = malloc(sizeof(int));
    *ptr_tam = tamanio;
    dictionary_put(tabla->asignaciones, key_dir, ptr_tam);
    
    log_info(ctx->logger, "## JID: %d - Asignación - Dirección Lógica: %d - Tamaño: %d", pid, dir_logica, tamanio);
    pthread_mutex_unlock(&ctx->m_paginacion);
    return dir_logica;
}

static void liberar_paginas_asignadas(t_contexto_placa* ctx, t_tabla_pagina* tabla, int start_page, int paginas_liberar) {
    for (int i = 0; i < paginas_liberar; i++) {
        int idx = start_page + i;
        if (idx < list_size(tabla->paginas)) {
            t_pagina* pag = list_get(tabla->paginas, idx);
            if (pag->presente && pag->frame != -1) {
                bitarray_clean_bit(ctx->frames_libres, pag->frame);
                ctx->paginas_en_ram[pag->frame] = NULL;
                pag->presente = false;
                pag->frame = -1;
            }
            if (pag->bloque_offload != -1) {
                bitarray_clean_bit(ctx->offload_libres, pag->bloque_offload);
                pag->bloque_offload = -1;
            }
        }
    }
}

void liberar_espacio(t_contexto_placa* ctx, int pid, int dir_logica) {
    pthread_mutex_lock(&ctx->m_paginacion);
    char key_pid[10];
    sprintf(key_pid, "%d", pid);
    t_tabla_pagina* tabla = dictionary_get(ctx->tablas_paginas, key_pid);
    if (!tabla) {
        pthread_mutex_unlock(&ctx->m_paginacion);
        return;
    }
    
    char key_dir[20];
    sprintf(key_dir, "%d", dir_logica);
    int* ptr_tam = dictionary_remove(tabla->asignaciones, key_dir);
    if (!ptr_tam) {
        pthread_mutex_unlock(&ctx->m_paginacion);
        return;
    }
    
    int tamanio = *ptr_tam;
    free(ptr_tam);
    
    int start_page = dir_logica / ctx->tam_pagina;
    int paginas_liberar = (int)ceil((double)tamanio / ctx->tam_pagina);
    
    liberar_paginas_asignadas(ctx, tabla, start_page, paginas_liberar);
    
    log_info(ctx->logger, "## JID: %d - Liberación - Dirección Lógica: %d - Tamaño: %d", pid, dir_logica, tamanio);
    pthread_mutex_unlock(&ctx->m_paginacion);
}

void finalizar_job_en_memoria(t_contexto_placa* ctx, int pid) {
    pthread_mutex_lock(&ctx->m_paginacion);
    char key_pid[10];
    sprintf(key_pid, "%d", pid);
    t_tabla_pagina* tabla = dictionary_remove(ctx->tablas_paginas, key_pid);
    if (tabla) {
        for (int i = 0; i < list_size(tabla->paginas); i++) {
            t_pagina* pag = list_get(tabla->paginas, i);
            if (pag->presente && pag->frame != -1) {
                bitarray_clean_bit(ctx->frames_libres, pag->frame);
                ctx->paginas_en_ram[pag->frame] = NULL;
            }
            if (pag->bloque_offload != -1) {
                bitarray_clean_bit(ctx->offload_libres, pag->bloque_offload);
            }
        }
        destruir_tabla_paginas(tabla);
    }
    
    // Also remove from instrucciones
    t_list* instrucciones = dictionary_remove(ctx->instrucciones_por_pid, key_pid);
    if (instrucciones) {
        list_destroy_and_destroy_elements(instrucciones, free);
    }
    pthread_mutex_unlock(&ctx->m_paginacion);
}

void deslockear_paginas(t_contexto_placa* ctx, int pid) {
    pthread_mutex_lock(&ctx->m_paginacion);
    char key_pid[10];
    sprintf(key_pid, "%d", pid);
    t_tabla_pagina* tabla = dictionary_get(ctx->tablas_paginas, key_pid);
    if (tabla) {
        bool hubo_deslockeo = false;
        for (int i = 0; i < list_size(tabla->paginas); i++) {
            t_pagina* pag = list_get(tabla->paginas, i);
            if (pag->lockeado) {
                pag->lockeado = false;
                hubo_deslockeo = true;
            }
        }
        if (hubo_deslockeo) {
            log_info(ctx->logger, "## JID: %d - Deslockeo de páginas", pid);
        }
    }
    pthread_mutex_unlock(&ctx->m_paginacion);
}

