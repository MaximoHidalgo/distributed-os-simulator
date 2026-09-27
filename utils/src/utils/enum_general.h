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
  // --- OPCODES CHECKPOINT 2 ---
  EJECUTAR_PCB,      // Planificador -> Core (Context Switch)
  FIN_QUANTUM,       // Core -> Planificador (Desalojo por Quantum en RR)
  FIN_PROCESO        // Core -> Planificador (El proceso finalizó)
};

typedef enum {
    ESTADO_NEW,
    ESTADO_READY,
    ESTADO_EXEC,
    ESTADO_BLOCKED,
    ESTADO_EXIT
} t_estado;


#endif