#ifndef PLANIFICADOR_SERVER_H_
#define PLANIFICADOR_SERVER_H_

#include "estructuras_planificador.h"

void iniciar_servidor_planificador(t_contexto_planificador* ctx);
void solicitar_cierre_planificador(void);
int conectarAPlaca(t_config* config);
int conectarStorage(t_config* config);
void operacionHandShakeComoCliente(int socketConexion, int moduloIndentificarse, int idSiEsNecesario, char* moduloServidor, t_log* logger);
void conectarseAServidores(t_contexto_planificador* ctx,t_config* config, t_log* logger);

void comunicar_a_Core_proceso_inicial(t_pcb_core proceso, t_contexto_planificador* ctx_comunicacion);

void iniciar_comunicacion_con_core(t_contexto_planificador* ctx);
void* hilo_escuchar_placa(void* arg);

#endif
