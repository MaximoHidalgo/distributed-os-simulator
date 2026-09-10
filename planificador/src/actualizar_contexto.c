#include "actualizar_contexto.h"

void actualizar_contexto_conexion(t_contexto_planificacion* ctx_plani,int modulo, int socket_conexion){
  switch (modulo)
  {
  case CORE:
    int idCore;  
    recv(socket_conexion,&idCore,sizeof(int),NULL);
    ctx_plani->sockets_planificador.sockets_de_conexiones.socket_conexion_a_cores[idCore] = socket_conexion;
    break;

  case PLACA:
    ctx_plani->sockets_planificador.sockets_de_conexiones.socket_conexion_placa = socket_conexion;
    break;

  case STORAGE:
    ctx_plani->sockets_planificador.sockets_de_conexiones.socket_conexion_placa = socket_conexion;
    break;

  default:
    break;
  }
}



