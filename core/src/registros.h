#ifndef REGISTROS_H_
#define REGISTROS_H_

#include <commons/string.h>
#include "utils/src/utils/dominio/estructuras_comunes.h"
#include <stddef.h>

uint32_t leer_registro(t_contexto_ejecucion* contexto, char* nombre_registro);
int obtener_tamanio_registro(char* nombre_registro);
void asignar_valor_a_registro(t_contexto_ejecucion* contexto, char* nombre_registro, uint32_t valor);
bool es_registro(char* nombre_registro);
uint32_t obtener_valor_parametro(t_contexto_ejecucion* contexto, char* param);

#endif // REGISTROS_H_