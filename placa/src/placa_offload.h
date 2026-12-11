#ifndef PLACA_OFFLOAD_H_
#define PLACA_OFFLOAD_H_

#include "placa_utils.h"

// Crea o inicializa el archivo de offload según la configuración de la placa
void inicializar_archivo_offload(t_contexto_placa* ctx);

// Lee un bloque de tamaño tam_pagina desde el offload hacia el buffer destino
void leer_bloque_offload(t_contexto_placa* ctx, int numero_bloque, void* destino);

// Escribe un bloque de tamaño tam_pagina desde el buffer hacia el offload
void escribir_bloque_offload(t_contexto_placa* ctx, int numero_bloque, void* buffer);

// Cierra y limpia el archivo de offload
void limpiar_archivo_offload(t_contexto_placa* ctx);

#endif
