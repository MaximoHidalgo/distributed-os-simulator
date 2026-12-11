#ifndef PLACA_PAGINACION_H_
#define PLACA_PAGINACION_H_

#include "placa_utils.h"
#include <commons/collections/dictionary.h>
#include <commons/collections/list.h>
#include <commons/bitarray.h>
#include <stdbool.h>

// Estructura de cada entrada en la tabla de páginas
typedef struct {
    int frame;          // Marco en RAM (si presente = true)
    int bloque_offload; // Bloque en archivo Offload
    bool presente;      // bit de Presencia
    bool modificado;    // bit de Modificado (M)
    bool uso;           // bit de Uso (U) para algoritmo Clock
    bool lockeado;      // True si la página está participando en una instrucción I/O
    long tiempo_carga;  // Timestamp para LRU
    int pid;            // ID del Proceso dueño
    int nro_pagina;     // Numero de pagina del proceso
} t_pagina;

// Tabla de páginas de un Job
typedef struct {
    t_list* paginas; // Contiene punteros a t_pagina
    t_dictionary* asignaciones; // Mapea dir_logica (string) a tamanio (int*)
} t_tabla_pagina;

void inicializar_paginacion(t_contexto_placa* ctx);
void limpiar_paginacion(t_contexto_placa* ctx);

int obtener_marco_de_pagina(t_contexto_placa* ctx, int pid, int nro_pagina);
void resolver_page_fault(t_contexto_placa* ctx, int pid, int nro_pagina);

void crear_job_en_memoria(t_contexto_placa* ctx, int pid);
int asignar_espacio(t_contexto_placa* ctx, int pid, int tamanio);
void liberar_espacio(t_contexto_placa* ctx, int pid, int dir_logica);
void finalizar_job_en_memoria(t_contexto_placa* ctx, int pid);
void deslockear_paginas(t_contexto_placa* ctx, int pid);
t_pagina* elegir_victima_reemplazo(t_contexto_placa* ctx);
long obtener_tiempo_actual(void);

#endif
