#ifndef PLANIFICADOR_SERVER_H_
#define PLANIFICADOR_SERVER_H_

#include "estructuras_planificador.h"

void iniciar_servidor_planificador(t_contexto_planificador* ctx);
int conectarAPlaca(t_config* config);
int conectarStorage(t_config* config);
char* moduloSegunCodigo(int modulo);
void operacionHandShakeComoCliente(int socketConexion, int moduloIndentificarse, int idSiEsNecesario, t_log* logger);
void conectarseAServidores(t_contexto_planificador* ctx,t_config* config, t_log* logger);
void iniciar_comunicacion_con_placa(t_contexto_planificador* ctx, int pid, char* path_codigo);
void iniciar_comunicacion_con_core(t_contexto_planificador* ctx);
void* hilo_escuchar_placa(void* arg);
void* atender_cliente(void* arg);

#endif
