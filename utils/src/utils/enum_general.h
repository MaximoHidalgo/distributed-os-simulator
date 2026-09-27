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
  HANDSHAKE_EXITOSO, HANDSHAKE_FALLIDO, EJECUTANDO_PROCESO, CPU_OCUPADO,
  FIN_QUANTUM,FIN_PROCESO,FINALIZAR_PROCESO,LIBERAR_CONTEXTO_EJECUCION,CONSULTA_CPU_LIBRE,
  //                        MENSAJES
  PATH_CODIGO, ATENDER_PROCESO, 
  FINALIZAR_JOB //LIBERAR PROCESO DE PLACA (SOLO LO NECESARIO), MENSAJE DE PARTE DE PLANI A PLACA
};

typedef enum {
    SIN_ESTADO,
    ESTADO_NEW,
    ESTADO_READY,
    ESTADO_EXEC,
    ESTADO_BLOCKED,
    ESTADO_EXIT
} t_estado;


#endif