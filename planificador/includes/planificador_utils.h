#ifndef PLANIFICADOR_UTILS_H_
#define PLANIFICADOR_UTILS_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <utils/sockets.h>
#include <utils/hello.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include "proceso.h"
typedef struct {
    uint32_t PC;
    uint32_t P0;
    uint32_t P1;
    uint32_t P2;
    uint32_t P3;
    uint32_t P4;
    uint32_t P5;
    uint32_t AX;
    uint32_t BX;
    uint32_t CX;
    uint32_t DX;
    uint32_t E1;
    uint32_t E2;
    uint32_t E3;
    
} t_registros;

// Estrcutura PCB 
typedef struct {
    int pid;
    t_estado estado;
    int quantum;
    t_registros registros;
} t_pcb;

typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    int socket_placa;
    int socket_storage;
    t_list* socket_cores;
} t_contexto_comunicacion; //cambio t_contexto_planificador por t_contexto_comunicacion

typedef struct {
    t_contexto_comunicacion* ctx;
    int socket_cliente;
} t_hilo_cliente;

typedef struct {
    t_contexto_ejecucion ctx_ejecucion;
    int id_proceso;
} t_pcb_core;

void inicializar_entorno_planificador(t_contexto_comunicacion* ctx, char* config_path);
void conectar_con_servidores(t_contexto_comunicacion* ctx);
void prepararConfiguraciones(t_contexto_comunicacion* ctx,int argc, char* config_path);
void iniciar_servidor_planificador(t_contexto_comunicacion* ctx);
void iniciar_proceso_0(t_contexto_comunicacion*, char*);

void comunicar_a_Core_proceso_inicial(t_pcb_core,t_contexto_comunicacion*);
void iniciar_comunicacion_con_placa(t_contexto_comunicacion* ctx, char*path_codigo);
void iniciar_comunicacion_con_core(t_contexto_comunicacion* ctx);
void iniciar_planificacion(t_contexto_comunicacion* ctx, char*path_codigo);

#endif
