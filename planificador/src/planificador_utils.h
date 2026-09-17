#ifndef PLANIFICADOR_UTILS_H_
#define PLANIFICADOR_UTILS_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <utils/sockets.h>
#include <utils/hello.h>
#include <commons/log.h>
#include <commons/config.h>


// Estrcutura PCB para Checkpoint 2
typedef struct {
    int pid;
    t_estado estado;
    int quantum;
} t_pcb;

typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    int socket_placa;
    int socket_storage;
    
    // Control de Cores
    int socket_cores[10];
    bool core_libre[10];
    pthread_mutex_t m_cores;

    // Configuración del Planificador
    char* algoritmo_planificacion;
    int quantum;

    // Colas de Estados
    t_list* cola_new;
    t_list* cola_ready;
    t_list* cola_exec;
    t_list* cola_exit;

    // Mutex de Sincronización
    pthread_mutex_t m_new;
    pthread_mutex_t m_ready;
    pthread_mutex_t m_exec;
    pthread_mutex_t m_exit;

    
    pthread_cond_t cond_hilos_ready; // Variable de condición para despertar al planificador
} t_contexto_planificador;



void inicializar_entorno_planificador(t_contexto_planificador* ctx, char* config_path);
void conectar_con_servidores(t_contexto_planificador* ctx);
void iniciar_servidor_planificador(t_contexto_planificador* ctx);
void iniciar_hilos_planificadores(t_contexto_planificador* ctx);
void crear_proceso_demo(t_contexto_planificador* ctx, int pid);

#endif
