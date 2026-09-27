#ifndef ENUM_GENERAL_H
#define ENUM_GENERAL_H

enum {
  //=======================================================================================================
  //                      DEFINICIONES UTILES DE TIPO ENUM
  SOCKET_CLIENTE, SOCKET_SERVIDOR,
  //=======================================================================================================
  //                      IDENTIFICACION DE MODULOS
  CORE, PLACA, STORAGE, PLANIFICADOR,
  //                      OPERACIONES
  HANDSHAKE, MENSAJE, EJECUTAR_PROCESO, 
  //                       RESPUESTAS
  HANDSHAKE_EXITOSO, HANDSHAKE_FALLIDO, EJECUTANDO_PROCESO, CPU_OCUPADO
};

#endif