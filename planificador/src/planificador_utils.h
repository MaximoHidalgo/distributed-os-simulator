#ifndef PLANIFICADOR_UTILS_H_
#define PLANIFICADOR_UTILS_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <utils/sockets/sockets.h>
#include <utils/hello/hello.h>
#include <string.h>
#include <commons/log.h>
#include <commons/config.h>
#include "proceso.h"
typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    int socket_placa;
    int socket_storage;
    
    // Control de Cores
    int socket_cores[10];
    bool core_libre[10];
    int core_pid[10];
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

void inicializar_entorno_planificador(t_contexto_planificador* ctx, char* config_path);
void conectar_con_servidores(t_contexto_planificador* ctx);
void prepararConfiguraciones(t_contexto_planificador* ctx, int argc, char* config_path);
void iniciar_servidor_planificador(t_contexto_planificador* ctx);
void iniciar_proceso_0(t_contexto_planificador* ctx, char* path_codigo);
void comunicar_a_Core_proceso_inicial(t_pcb_core proceso, t_contexto_planificador* ctx);
void iniciar_comunicacion_con_placa(t_contexto_planificador* ctx, int pid, char* path_codigo);
void iniciar_comunicacion_con_core(t_contexto_planificador* ctx);
void iniciar_planificacion(t_contexto_planificador* ctx, char* path_codigo);

// Faltantes de antes
void iniciar_hilos_planificadores(t_contexto_planificador* ctx);
void* hilo_largo_plazo(void* arg);
t_pcb* crear_pcb(t_contexto_planificador* ctx, int pid);
void ingresar_proceso_al_sistema(t_contexto_planificador* ctx, char* path);
void encolar_en_ready(t_contexto_planificador* ctx, t_pcb* pcb);

#endif
