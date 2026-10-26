#include "registros.h"
#include <stdlib.h>

typedef struct {
    char* nombre;
    size_t offset;
    int tamanio;
} t_registro_info;

static const t_registro_info tabla_registros[] = {
    {"PC", offsetof(t_contexto_ejecucion, PC), 4},
    {"P0", offsetof(t_contexto_ejecucion, P0), 4},
    {"P1", offsetof(t_contexto_ejecucion, P1), 4},
    {"P2", offsetof(t_contexto_ejecucion, P2), 4},
    {"P3", offsetof(t_contexto_ejecucion, P3), 4},
    {"P4", offsetof(t_contexto_ejecucion, P4), 4},
    {"P5", offsetof(t_contexto_ejecucion, P5), 4},
    {"AX", offsetof(t_contexto_ejecucion, AX), 4},
    {"BX", offsetof(t_contexto_ejecucion, BX), 4},
    {"CX", offsetof(t_contexto_ejecucion, CX), 4},
    {"DX", offsetof(t_contexto_ejecucion, DX), 4},
    {"E1", offsetof(t_contexto_ejecucion, E1), 4},
    {"E2", offsetof(t_contexto_ejecucion, E2), 4},
    {"E3", offsetof(t_contexto_ejecucion, E3), 4},
};

// -------------------------------------------------------------
// PRIVATE FUNCTIONS
// -------------------------------------------------------------

static const int NUM_REGISTROS = sizeof(tabla_registros) / sizeof(tabla_registros[0]);

static const t_registro_info* buscar_registro(char* nombre_registro) {
    for (int i = 0; i < NUM_REGISTROS; i++) {
        if (string_equals_ignore_case(nombre_registro, tabla_registros[i].nombre)) {
            return &tabla_registros[i];
        }
    }
    return NULL;
}

static void* obtener_puntero_registro(t_contexto_ejecucion* contexto, const t_registro_info* info) {
    // 1. Obtenemos la dirección de memoria base donde arranca el struct de contexto
    void* direccion_base_struct = (void*)contexto;
    
    // 2. Nos movemos 'offset' bytes hacia adelante para encontrar la dirección exacta del registro
    void* direccion_registro_exacto = direccion_base_struct + info->offset;
    
    return direccion_registro_exacto;
}

// -------------------------------------------------------------
// PUBLIC FUNCTIONS
// -------------------------------------------------------------

uint32_t leer_registro(t_contexto_ejecucion* contexto, char* nombre_registro) {
    const t_registro_info* info = buscar_registro(nombre_registro);
    
    if (info != NULL) {
        void* puntero_al_registro = obtener_puntero_registro(contexto, info);
        return *(uint32_t*)puntero_al_registro;
    }
    return 0; // Registro no encontrado
}

int obtener_tamanio_registro(char* nombre_registro) {
    const t_registro_info* info = buscar_registro(nombre_registro);
    if (info != NULL) return info->tamanio;
    return 0;
}

void asignar_valor_a_registro(t_contexto_ejecucion* contexto, char* nombre_registro, uint32_t valor) {
    const t_registro_info* info = buscar_registro(nombre_registro);
    
    if (info != NULL) {
        void* puntero_al_registro = obtener_puntero_registro(contexto, info);
        *(uint32_t*)puntero_al_registro = valor;
    }
}

bool es_registro(char* nombre_registro) {
    if (nombre_registro == NULL) return false;
    return buscar_registro(nombre_registro) != NULL;
}

uint32_t obtener_valor_parametro(t_contexto_ejecucion* contexto, char* param) {
    if (param == NULL) return 0;
    if (es_registro(param)) {
        return leer_registro(contexto, param);
    }
    return (uint32_t)atoi(param);
}