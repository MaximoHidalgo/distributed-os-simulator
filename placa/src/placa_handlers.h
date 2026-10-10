#ifndef PLACA_HANDLERS_H
#define PLACA_HANDLERS_H

#include "placa_utils.h"

void procesar_mensaje_planificador(t_contexto_placa* ctx, int socket_cliente);
void procesar_mensaje_core(t_contexto_placa* ctx, int socket_cliente, int core_id);
void procesar_crear_job(t_contexto_placa* ctx, int socket_cliente);
void procesar_pedir_tam_pagina(t_contexto_placa* ctx, int socket_cliente);
void procesar_leer_instruccion(t_contexto_placa* ctx, int socket_cliente, int core_id);
void procesar_pedir_marco(t_contexto_placa* ctx, int socket_cliente, int core_id);
void procesar_resolver_page_fault(t_contexto_placa* ctx, int socket_cliente);
void procesar_leer_memoria(t_contexto_placa* ctx, int socket_cliente, int core_id);
void procesar_escribir_memoria(t_contexto_placa* ctx, int socket_cliente, int core_id);
void procesar_asignar_espacio(t_contexto_placa* ctx, int socket_cliente);
void procesar_liberar_espacio(t_contexto_placa* ctx, int socket_cliente);
void procesar_finalizar_job(t_contexto_placa* ctx, int socket_cliente);
void procesar_deslockeo_paginas(t_contexto_placa* ctx, int socket_cliente);

#endif
