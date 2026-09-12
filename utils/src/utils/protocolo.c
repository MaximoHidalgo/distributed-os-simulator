#include "protocolo.h"

//=======================================================================================================
//                      FUNCIONES DE BUFFER

t_buffer* buffer_create(void) {
    t_buffer* buffer = malloc(sizeof(t_buffer));
    buffer->size = 0;
    buffer->stream = NULL;
    return buffer;
}

void buffer_destroy(t_buffer* buffer) {
    if (buffer != NULL) {
        if (buffer->stream != NULL) {
            free(buffer->stream);
        }
        free(buffer);
    }
}

void buffer_add(t_buffer* buffer, void* payload, int size) {
    if (buffer->size == 0) {
        buffer->stream = malloc(size);
    } else {
        buffer->stream = realloc(buffer->stream, buffer->size + size);
    }
    memcpy(buffer->stream + buffer->size, payload, size);
    buffer->size += size;
}

void buffer_add_int(t_buffer* buffer, int value) {
    buffer_add(buffer, &value, sizeof(int));
}

void buffer_add_string(t_buffer* buffer, char* value) {
    int length = strlen(value) + 1; // Includes null terminator
    buffer_add_int(buffer, length);
    buffer_add(buffer, value, length);
}

//=======================================================================================================
//                      FUNCIONES DE LECTURA DE BUFFER

t_buffer_reader* buffer_reader_create(t_buffer* buffer) {
    t_buffer_reader* reader = malloc(sizeof(t_buffer_reader));
    reader->buffer = buffer;
    reader->offset = 0;
    return reader;
}

void buffer_reader_destroy(t_buffer_reader* reader) {
    if (reader != NULL) {
        free(reader);
    }
}

void* buffer_read(t_buffer_reader* reader, int size) {
    void* result = reader->buffer->stream + reader->offset;
    reader->offset += size;
    return result;
}

int buffer_read_int(t_buffer_reader* reader) {
    int* ptr = (int*)buffer_read(reader, sizeof(int));
    return *ptr;
}

char* buffer_read_string(t_buffer_reader* reader) {
    int length = buffer_read_int(reader);
    char* str = malloc(length);
    memcpy(str, buffer_read(reader, length), length);
    return str;
}
