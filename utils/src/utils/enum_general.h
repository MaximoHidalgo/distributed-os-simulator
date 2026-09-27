#ifndef ENUM_GENERAL_H
#define ENUM_GENERAL_H

enum {
    //=======================================================================================================
    //                      DEFINICIONES UTILES DE TIPO ENUM
    SOCKET_CLIENTE, SOCKET_SERVIDOR,

    //=======================================================================================================
    //                      IDENTIFICACION DE MODULOS
    CORE, PLACA, STORAGE, PLANIFICADOR,

    //=======================================================================================================
    //                      OPERACIONES
    HANDSHAKE, MENSAJE,
    GUARDAR_CHECKPOINT,
    CARGAR_CHECKPOINT,
    ELIMINAR_CHECKPOINT,

    //=======================================================================================================
    //                      RESPUESTAS
    HANDSHAKE_EXITOSO,
    HANDSHAKE_FALLIDO,
    CHECKPOINT_OK,
    CHECKPOINT_ERROR
};

#endif