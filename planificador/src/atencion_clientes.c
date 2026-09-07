#include "atencion_clientes.h"

void* atender_cliente(t_parametros_conexion* parametros_conexion){
  switch (parametros_conexion->tipo_operacion)
  {
    case HANDSHAKE:
      /* code */
    break;
    
    case RECIBIR_MENSAJE:
      /* code */
    break;
    
    default:
    break;
  }

}