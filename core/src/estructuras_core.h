#ifndef ESTRUCTURAS_CORE_H
#define ESTRUCTURAS_CORE_H

#include <commons/log.h>
#include <commons/config.h>
#include <utils/dominio/estructuras_comunes.h>
#include <utils/protocolo/protocolo.h>
#include <utils/hello/hello.h>

typedef struct {
    int id_core;
    t_config* config;
    t_log* logger;
    int socket_planificador;
    int socket_placa;
    uint32_t pagina_fault;
    uint32_t tam_pagina;
    bool paginas_lockeadas;
    bool interrupcion_quantum_pendiente;
    bool error_comunicacion;
} t_contexto_core;

// El contexto del Job actual (agregado para tener el JID a mano sin modificar el struct del Planificador)
typedef struct {
    uint32_t jid;
    t_contexto_ejecucion* ctx_ejecucion;
    t_list* syscall_fisicas; // Lista de enteros (t_fisica o algo así)
    char syscall_param[256];
} t_job_actual;

typedef struct {
    char* identificador;
    char* parametro1; //Ej: "AX", "10"
    char* parametro2; //Ej: "6", "BX" 
    char* parametro3; //Por las dudas
    char* parametro4; //Para FORWARD y BACKWARD (tienen 4 parametros)
} t_instruccion;

#endif // ESTRUCTURAS_CORE_H
