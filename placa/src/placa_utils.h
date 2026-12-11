#ifndef PLACA_UTILS_H_
#define PLACA_UTILS_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <utils/sockets/sockets.h>
#include <utils/hello/hello.h>
#include <commons/log.h>
#include <commons/config.h>
#include <commons/collections/dictionary.h>
#include <commons/bitarray.h>
#include <commons/string.h>

typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    int socket_cores[10];

    // Nuevos campos de configuración para Memoria y Offload
    int tam_memoria;
    int tam_pagina;
    int retardo_memoria;
    char* algoritmo_reemplazo;
    char* path_instrucciones;
    char* path_offload;
    int tam_offload;
    int retardo_offload;

    // Archivo de Offload
    FILE* archivo_offload;

    // Estructuras Paginacion
    void* memoria_principal;
    void* bitarray_mem_raw;
    t_bitarray* frames_libres;

    void* bitarray_off_raw;
    t_bitarray* offload_libres;

    t_dictionary* tablas_paginas;
    t_dictionary* instrucciones_por_pid;
    
    // Inverted page table for replacement algorithms
    void** paginas_en_ram; 
    int puntero_clock;

    // Mutexes de Sincronizacion Concurrente
    pthread_mutex_t m_paginacion;
    pthread_mutex_t m_offload_file;
    pthread_mutex_t m_memoria_ram;
} t_contexto_placa;


#endif
