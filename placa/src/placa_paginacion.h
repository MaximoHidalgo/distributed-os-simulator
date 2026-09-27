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
} t_pagina;

// Tabla de páginas de un Job
typedef struct {
    t_list* paginas; // Contiene punteros a t_pagina
} t_tabla_pagina;

void inicializar_paginacion(t_contexto_placa* ctx);
void limpiar_paginacion(t_contexto_placa* ctx);

#endif
