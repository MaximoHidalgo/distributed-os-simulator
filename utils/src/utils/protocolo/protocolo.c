#include "../protocolo/protocolo.h"
#include <string.h>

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
    if (size <= 0 || payload == NULL) return;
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

void buffer_add_uint32(t_buffer* buffer, uint32_t value) {
    buffer_add(buffer, &value, sizeof(uint32_t));
}

void buffer_add_string(t_buffer* buffer, char* value) {
    int length = strlen(value) + 1; // Includes null terminator
    buffer_add_int(buffer, length);
    buffer_add(buffer, value, length);
}

void buffer_add_stream(t_buffer* buffer, void* stream, int size) {
    buffer_add(buffer, stream, size);
}

void buffer_add_contexto(t_buffer* buffer, t_contexto_ejecucion* ctx) {
    buffer_add_uint32(buffer, ctx->PC);
    buffer_add_uint32(buffer, ctx->P0);
    buffer_add_uint32(buffer, ctx->P1);
    buffer_add_uint32(buffer, ctx->P2);
    buffer_add_uint32(buffer, ctx->P3);
    buffer_add_uint32(buffer, ctx->P4);
    buffer_add_uint32(buffer, ctx->P5);
    buffer_add_uint32(buffer, ctx->AX);
    buffer_add_uint32(buffer, ctx->BX);
    buffer_add_uint32(buffer, ctx->CX);
    buffer_add_uint32(buffer, ctx->DX);
    buffer_add_uint32(buffer, ctx->E1);
    buffer_add_uint32(buffer, ctx->E2);
    buffer_add_uint32(buffer, ctx->E3);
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

uint32_t buffer_read_uint32(t_buffer_reader* reader) {
    uint32_t* ptr = (uint32_t*)buffer_read(reader, sizeof(uint32_t));
    return *ptr;
}

char* buffer_read_string(t_buffer_reader* reader) {
    int length = buffer_read_int(reader);
    char* str = malloc(length);
    memcpy(str, buffer_read(reader, length), length);
    return str;
}

void* buffer_read_stream(t_buffer_reader* reader, int size) {
    void* stream = malloc(size);
    memcpy(stream, buffer_read(reader, size), size);
    return stream;
}

t_contexto_ejecucion buffer_read_contexto(t_buffer_reader* reader) {
    t_contexto_ejecucion ctx;
    ctx.PC = buffer_read_uint32(reader);
    ctx.P0 = buffer_read_uint32(reader);
    ctx.P1 = buffer_read_uint32(reader);
    ctx.P2 = buffer_read_uint32(reader);
    ctx.P3 = buffer_read_uint32(reader);
    ctx.P4 = buffer_read_uint32(reader);
    ctx.P5 = buffer_read_uint32(reader);
    ctx.AX = buffer_read_uint32(reader);
    ctx.BX = buffer_read_uint32(reader);
    ctx.CX = buffer_read_uint32(reader);
    ctx.DX = buffer_read_uint32(reader);
    ctx.E1 = buffer_read_uint32(reader);
    ctx.E2 = buffer_read_uint32(reader);
    ctx.E3 = buffer_read_uint32(reader);
    return ctx;
}
