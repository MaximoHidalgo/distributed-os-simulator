#ifndef TABLA_DE_OPERACIONES_H
#define TABLA_DE_OPERACIONES_H

#include "estructuras_de_comunicacion.h"
typedef void (*t_funcion_operacion)(t_parametros_atencion_cliente*);

typedef struct {
    int codigo;
    t_funcion_operacion funcion;
} t_entrada;


// t_entrada tabla[] = {
//     {HANDSHAKE, atender_handshake},
//     {MENSAJE, atender_mensaje},
//     {FINALIZAR, atender_finalizar}
// };


#endif