#ifndef ESTRUCTURAS_COMUNES_H
#define ESTRUCTURAS_COMUNES_H

#include <stdint.h>

// Contexto de Ejecucion de un Job (Estado de los registros de CPU)
typedef struct {
    uint32_t PC;
    uint32_t P0;
    uint32_t P1;
    uint32_t P2;
    uint32_t P3;
    uint32_t P4;
    uint32_t P5;
    uint32_t AX;
    uint32_t BX;
    uint32_t CX;
    uint32_t DX;
    uint32_t E1;
    uint32_t E2;
    uint32_t E3;
} t_contexto_ejecucion;

#endif
