#ifndef PROTOCOLO_H
#define PROTOCOLO_H

#include <stdlib.h>
#include <string.h>
#include <stdint.h>

//=======================================================================================================
//                      ESTRUCTURAS DE SERIALIZACION

typedef struct {
    int size;
    void* stream;
} t_buffer;

typedef struct {
    t_buffer* buffer;
    int offset;
} t_buffer_reader;

//=======================================================================================================
//                      FUNCIONES DE BUFFER

t_buffer* buffer_create(void);

void buffer_destroy(t_buffer* buffer);

void buffer_add(t_buffer* buffer, void* payload, int size);

void buffer_add_int(t_buffer* buffer, int value);

void buffer_add_string(t_buffer* buffer, char* value);

//=======================================================================================================
//                      FUNCIONES DE LECTURA DE BUFFER

t_buffer_reader* buffer_reader_create(t_buffer* buffer);

void buffer_reader_destroy(t_buffer_reader* reader);

void* buffer_read(t_buffer_reader* reader, int size);

int buffer_read_int(t_buffer_reader* reader);

char* buffer_read_string(t_buffer_reader* reader);

#endif