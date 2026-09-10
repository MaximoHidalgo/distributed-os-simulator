#ifndef UTILS_HELLO_H_
#define UTILS_HELLO_H_

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdbool.h>


#include <commons/log.h>
#include <commons/config.h>
/**
* @brief Imprime un saludo por consola
* @param quien Módulo desde donde se llama a la función
* @return No devuelve nada
*/
void saludar(char* quien);
void preparacionConfig(t_config**,char*);
void preparacionLogger(t_config*, t_log**,char*);
void preparacionBasica_config_logger(t_config**,char*,t_log**,char*);

#endif
