#include "placa_paginacion.h"
#include "placa_offload.h"
#include <math.h>
#include <string.h>

void inicializar_paginacion(t_contexto_placa* ctx) {
    // 1. Reservar Memoria Principal (RAM)
    ctx->memoria_principal = malloc(ctx->tam_memoria);
    if (!ctx->memoria_principal) {
        log_error(ctx->logger, "Fallo al reservar Memoria Principal");
        exit(EXIT_FAILURE);
    }
    memset(ctx->memoria_principal, 0, ctx->tam_memoria);

    // 2. Inicializar Bitarray de Marcos (RAM)
    int frames_totales = ctx->tam_memoria / ctx->tam_pagina;
    int bytes_bitarray_mem = (int)ceil((double)frames_totales / 8.0);
    ctx->bitarray_mem_raw = malloc(bytes_bitarray_mem);
    memset(ctx->bitarray_mem_raw, 0, bytes_bitarray_mem); // 0 = libre
    ctx->frames_libres = bitarray_create_with_mode(ctx->bitarray_mem_raw, bytes_bitarray_mem, LSB_FIRST);
    
    // Inicializar tabla invertida (para clock/lru)
    ctx->paginas_en_ram = malloc(sizeof(void*) * frames_totales);
    for(int i = 0; i < frames_totales; i++) {
        ctx->paginas_en_ram[i] = NULL;
    }
    ctx->puntero_clock = 0;

    // 3. Inicializar Bitarray de Offload
    int bloques_totales = ctx->tam_offload / ctx->tam_pagina;
    int bytes_bitarray_off = (int)ceil((double)bloques_totales / 8.0);
    ctx->bitarray_off_raw = malloc(bytes_bitarray_off);
    memset(ctx->bitarray_off_raw, 0, bytes_bitarray_off); // 0 = libre
    ctx->offload_libres = bitarray_create_with_mode(ctx->bitarray_off_raw, bytes_bitarray_off, LSB_FIRST);

    // 4. Inicializar diccionario de tablas de paginas
    ctx->tablas_paginas = dictionary_create();

    log_info(ctx->logger, "Paginacion inicializada. Marcos RAM: %d | Bloques Offload: %d", frames_totales, bloques_totales);
}

static void destruir_tabla_paginas(void* tp_ptr) {
    t_tabla_pagina* tp = (t_tabla_pagina*)tp_ptr;
    if (tp->paginas) list_destroy_and_destroy_elements(tp->paginas, free);
    free(tp);
}

void limpiar_paginacion(t_contexto_placa* ctx) {
    if (ctx->memoria_principal) free(ctx->memoria_principal);
    
    if (ctx->frames_libres) bitarray_destroy(ctx->frames_libres);
    if (ctx->bitarray_mem_raw) free(ctx->bitarray_mem_raw);

    if (ctx->offload_libres) bitarray_destroy(ctx->offload_libres);
    if (ctx->bitarray_off_raw) free(ctx->bitarray_off_raw);
    
    if (ctx->paginas_en_ram) free(ctx->paginas_en_ram);

    // [TODO] iterar el diccionario y destruir la lista de paginas de cada job
    if (ctx->tablas_paginas) dictionary_destroy_and_destroy_elements(ctx->tablas_paginas, destruir_tabla_paginas);
}

#include <sys/time.h>

long obtener_tiempo_actual() {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000) + (tv.tv_usec / 1000);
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

t_pagina* elegir_victima_reemplazo(t_contexto_placa* ctx) {
    int frames_totales = ctx->tam_memoria / ctx->tam_pagina;
    
    if (strcasecmp(ctx->algoritmo_reemplazo, "LRU") == 0) {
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
    } else { // CLOCK-M
        t_pagina* victima = NULL;
        
        while(victima == NULL) {
            // Pasada 1: 0, 0 sin modificar U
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
            
            // Pasada 2: 0, 1 modificando U
            puntero_inicial = ctx->puntero_clock;
            do {
                t_pagina* pag = (t_pagina*)ctx->paginas_en_ram[ctx->puntero_clock];
                if (pag != NULL && !pag->lockeado) {
                    if (!pag->uso && pag->modificado) {
                        victima = pag;
                        break;
                    }
                    pag->uso = false; // Bajar bit de uso
                }
                ctx->puntero_clock = (ctx->puntero_clock + 1) % frames_totales;
            } while(ctx->puntero_clock != puntero_inicial);
        }
        
        // El puntero quedara apuntando a la pagina siguiente luego de desalojar
        ctx->puntero_clock = (victima->frame + 1) % frames_totales;
        return victima;
    }
}

int obtener_marco_de_pagina(t_contexto_placa* ctx, int pid, int nro_pagina) {
    char key_pid[10];
    sprintf(key_pid, "%d", pid);
    t_tabla_pagina* tp = dictionary_get(ctx->tablas_paginas, key_pid);
    if (!tp) return -1;
    
    // Buscar pagina
    for(int i = 0; i < list_size(tp->paginas); i++) {
        t_pagina* pag = list_get(tp->paginas, i);
        if (pag->nro_pagina == nro_pagina) {
            if (pag->presente) {
                pag->uso = true; // Actualizar bit de uso
                return pag->frame;
            }
            return -1;
        }
    }
    return -1;
}

void resolver_page_fault(t_contexto_placa* ctx, int pid, int nro_pagina) {
    char key_pid[10];
    sprintf(key_pid, "%d", pid);
    t_tabla_pagina* tp = dictionary_get(ctx->tablas_paginas, key_pid);
    if (!tp) {
        tp = malloc(sizeof(t_tabla_pagina));
        tp->paginas = list_create();
        dictionary_put(ctx->tablas_paginas, strdup(key_pid), tp);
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
            exit(EXIT_FAILURE);
        }
        pag->bloque_offload = bloque;
        pag->lockeado = false;
        list_add(tp->paginas, pag);
    }
    
    int frame_libre = buscar_marco_libre(ctx);
    if (frame_libre == -1) {
        t_pagina* victima = elegir_victima_reemplazo(ctx);
        log_info(ctx->logger, "REEMPLAZO - PID %d Pagina %d a Offload, Victima PID %d Pagina %d (Frame %d)", pid, nro_pagina, victima->pid, victima->nro_pagina, victima->frame);
        
        // Escribir victima a offload
        usleep(ctx->retardo_offload * 1000); // Retardo Offload
        void* ram_src = ctx->memoria_principal + (victima->frame * ctx->tam_pagina);
        escribir_bloque_offload(ctx, victima->bloque_offload, ram_src);
        
        victima->presente = false;
        victima->uso = false;
        victima->modificado = false;
        
        frame_libre = victima->frame;
    } else {
        log_info(ctx->logger, "RAM NO LLENA - Asignando marco libre %d a PID %d Pag %d", frame_libre, pid, nro_pagina);
    }
    
    // Leer pagina a RAM
    usleep(ctx->retardo_offload * 1000); // Retardo Offload lectura
    void* ram_dest = ctx->memoria_principal + (frame_libre * ctx->tam_pagina);
    leer_bloque_offload(ctx, pag->bloque_offload, ram_dest);
    
    // Actualizar pag
    pag->frame = frame_libre;
    pag->presente = true;
    pag->uso = true;
    pag->modificado = false;
    pag->tiempo_carga = obtener_tiempo_actual();
    
    // Poner en tabla invertida
    ctx->paginas_en_ram[frame_libre] = pag;
}
