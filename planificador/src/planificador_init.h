#ifndef PLANIFICADOR_INIT_H_
#define PLANIFICADOR_INIT_H_

#include "estructuras_planificador.h"
void validarArgumentos(int argc);
void iniciarPlanificador(t_contexto_planificador* ctx, char* codigoPath);
void prepararPlanificador(t_contexto_planificador* ctx, int argc, char* pathConfig);
void finalizarPlanificador(t_contexto_planificador* ctx);
void inicializarConfiguracion(t_contexto_planificador* ctx, char* pathConfig);
t_config* crearConfig(char* pathConfig);
void validarConfig(t_config* config);
t_log* crearLogger(char* nivelLog);
void cargarConfiguracion(t_contexto_planificador* ctx, char* pathConfig);
void cargarLogger(t_contexto_planificador* ctx);
void iniciarlizarControladoresDeSincronizacion(t_contexto_planificador* ctx);
void inicializarListas(t_contexto_planificador* ctx);

#endif
