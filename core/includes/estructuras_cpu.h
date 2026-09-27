#ifndef ESTRUCTURAS_CPU_H
#define ESTRUCTURAS_CPU_H

#include <commons/log.h>
#include <commons/config.h>
#include "planificador/includes/proceso.h" // Acá está definido t_contexto_ejecucion actualmente en su repo

typedef struct {
    char* id_cpu;
    t_config* config;
    t_log* logger;
    int socket_planificador;
    int socket_placa;
} t_cpu_context;

// El contexto del Job actual (agregado para tener el JID a mano sin modificar el struct del Planificador)
typedef struct {
    uint32_t jid;
    t_contexto_ejecucion* ctx_ejecucion;
} t_job_actual;

typedef struct {
    char* identificador;
    char* parametro1; //Ej: "AX", "10"
    char* parametro2; //Ej: "6", "BX" 
    char* parametro3; //Por las dudas
    char* parametro4; //Para FORWARD y BACKWARD (tienen 4 parametros)
} t_instruccion;

#endif // ESTRUCTURAS_CPU_H
