#ifndef MMU_H_
#define MMU_H_

#include "estructuras_core.h"
#include <stdint.h>

#define MMU_PAGE_FAULT (-1)
#define MMU_ERROR_COMUNICACION (-2)

// Función principal de traducción de MMU (Paginación)
// Devuelve 0 si hubo éxito y guarda la dir física en el puntero.
// Devuelve MMU_PAGE_FAULT (-1) si hubo PAGE FAULT.
// Devuelve MMU_ERROR_COMUNICACION (-2) si falló la comunicación o se solicitó cierre.
int mmu_traducir(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t tam_pagina, uint32_t* dir_fisica);

// Auxiliar: Calcula cuántas páginas abarca una lectura/escritura y las traduce.
// Retorna una lista de t_traduccion_fisica, o NULL si hay page fault en alguna.
typedef struct {
    uint32_t dir_fisica;
    uint32_t tam_a_leer;
} t_traduccion_fisica;

t_list* traducir_rango_logico(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t tam_total, uint32_t tam_pagina);

int mmu_leer_memoria(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t size, void* dest);
int mmu_escribir_memoria(t_contexto_core* ctx, uint32_t jid, uint32_t dir_logica, uint32_t size, void* src);

#endif // MMU_H_