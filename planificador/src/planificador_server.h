#ifndef PLANIFICADOR_SERVER_H_
#define PLANIFICADOR_SERVER_H_

#include "estructuras_planificador.h"

void iniciar_servidor_planificador(t_contexto_planificador* ctx);
void conectar_con_servidores(t_contexto_planificador* ctx);
void iniciar_comunicacion_con_placa(t_contexto_planificador* ctx, int pid, char* path_codigo);
void iniciar_comunicacion_con_core(t_contexto_planificador* ctx);
void* hilo_escuchar_placa(void* arg);

#endif
