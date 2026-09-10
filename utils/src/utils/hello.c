#include <utils/hello.h>

void saludar(char* quien) {
    printf("Hola desde %s!!\n", quien);
}

void preparacionConfig(t_config** config_planificador,char* ubicacion_config){
  *config_planificador = config_create (ubicacion_config);
}
void preparacionLogger(t_config* config_planificador, t_log** logger, char*name_proceso_log){
  char* level_log = config_get_string_value (config_planificador, "LOG_LEVEL");
  int log_level = atoi(level_log);
  *logger = log_create("log.log", name_proceso_log, 1, log_level);
}
void preparacionBasica_config_logger(t_config** config_planificador,char* path_config,t_log**logger,char*name_proceso_log){
  preparacionConfig(config_planificador,path_config);
  preparacionLogger(*config_planificador, logger,name_proceso_log);
}