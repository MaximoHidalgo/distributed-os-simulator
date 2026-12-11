#ifndef ESTRUCTURAS_PLANIFICADOR_H_
#define ESTRUCTURAS_PLANIFICADOR_H_

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>

#include <utils/sockets/sockets.h>
#include <utils/hello/hello.h>
#include <utils/protocolo/protocolo.h>

#include <commons/log.h>
#include <commons/config.h>

#include "proceso.h"
#include "enum_planificador.h"

typedef struct {
    int id;
    int socket;
    bool libre;
    int pid;
    uint64_t dispatch_id;
} t_core;

typedef struct t_contexto_planificador {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    int socket_placa;
    int socket_storage;
    
    // Registro dinámico de Cores, protegido por m_cores
    t_list* cores;
    pthread_mutex_t m_cores;

    // Configuración del Planificador
    char* algoritmo_planificacion;
    int quantum;
    double hrrn_alfa;
    double estimacion_inicial;
    int grado_multiprogramacion;

    // Colas de Estados
    t_list* cola_new;
    t_list* cola_ready;
    t_list* cola_exec;
    t_list* cola_blocked;
    t_list* cola_exit;

    // Mutex de Sincronización
    pthread_mutex_t m_new;
    pthread_mutex_t m_ready;
    pthread_mutex_t m_exec;
    pthread_mutex_t m_blocked;
    pthread_mutex_t m_exit;
    pthread_mutex_t m_placa_sync;
    pthread_mutex_t m_storage_sync;

    pthread_cond_t cond_hilos_ready; // Variable de condición para despertar al planificador
    sem_t sem_cores_libres; // Para no hacer busy waiting de cores
    sem_t sem_multiprogramacion;
    sem_t sem_new_jobs;

    // Servicios
    t_list* cola_loader;
    t_list* cola_labeler;
    t_list* cola_logger;

    pthread_mutex_t m_loader;
    pthread_mutex_t m_labeler;
    pthread_mutex_t m_logger;

    sem_t sem_loader;
    sem_t sem_labeler;
    sem_t sem_logger;

    // Control de ciclo de vida para cierre ordenado
    volatile sig_atomic_t ejecutando;
    pthread_t th_corto_plazo;
    pthread_t th_largo_plazo;
    pthread_t th_loader;
    pthread_t th_labeler;
    pthread_t th_logger;
    bool hilos_planificadores_activos;
    bool hilos_servicios_activos;
} t_contexto_planificador;

typedef struct {
    uint32_t dir_fisica;
    uint32_t tam_a_leer;
} t_traduccion_fisica;

typedef struct {
    t_contexto_planificador* ctx;
    int socket_cliente;
} t_hilo_cliente;

typedef struct {
    t_contexto_ejecucion ctx_ejecucion;
    int id_proceso;
} t_pcb_core;

typedef struct {
    t_contexto_planificador* ctx;
    int core_id;
    int pid;
    uint64_t dispatch_id;
} t_argumentos_quantum;

typedef struct {
    t_contexto_planificador* ctx;
    t_pcb* pcb;
    int operacion;
    char* param;
    t_list* fisicas;
} t_syscall_args;

extern int next_jid;

#endif
