#include "../hello/hello.h"

void saludar(char* quien) {
    printf("Hola desde %s!!\n", quien);
}

void preparacionConfig(t_config** config, char* ubicacion_config){
  *config = config_create(ubicacion_config);
}

void preparacionLogger(t_config* config, t_log** logger, char* name_proceso_log){
  char* level_log = "INFO";
  if (config_has_property(config, "LOG_LEVEL")) {
      level_log = config_get_string_value(config, "LOG_LEVEL");
  }
  t_log_level log_level = log_level_from_string(level_log);
  
  char nombre_archivo_log[50];
  sprintf(nombre_archivo_log, "%s.log", name_proceso_log);
  
  *logger = log_create(nombre_archivo_log, name_proceso_log, 1, log_level);
}

void preparacionBasica_config_logger(t_config** config, char* path_config, t_log** logger, char* name_proceso_log){
  preparacionConfig(config, path_config);
  preparacionLogger(*config, logger, name_proceso_log);
}

//                          HANDSHAKES
int realizar_handshake(int socket_conexion, int modulo_id, int id_opcional){
  t_buffer* payload = buffer_create();
  buffer_add_int(payload, modulo_id);
  buffer_add_int(payload, id_opcional);
  
  enviar_paquete(socket_conexion, HANDSHAKE, payload);
  buffer_destroy(payload);
  
  int respuesta_handshake = HANDSHAKE_FALLIDO;
  if (recv(socket_conexion, &respuesta_handshake, sizeof(int), MSG_WAITALL) <= 0) {
      return HANDSHAKE_FALLIDO;
  }
  
  return respuesta_handshake;
}

bool recibir_handshake(int socket_cliente, int* modulo_id, int* id_opcional) {
    int op_code = recibir_operacion(socket_cliente);
    if (op_code == HANDSHAKE) {
        t_buffer* buffer = recibir_buffer(socket_cliente);
        t_buffer_reader* reader = buffer_reader_create(buffer);
        
        *modulo_id = buffer_read_int(reader);
        *id_opcional = buffer_read_int(reader);
        
        buffer_reader_destroy(reader);
        buffer_destroy(buffer);
        return true;
    }
    return false;
}

void atender_respuesta_handshake(int respuesta_handshake, t_log* logger, char* nameModulo){
  if(respuesta_handshake == HANDSHAKE_EXITOSO) {
      log_info(logger, "## Conectado a %s exitosamente", nameModulo);
  } else if(respuesta_handshake == HANDSHAKE_FALLIDO){
      log_error(logger, "## Fallo de Handshake con %s", nameModulo);
  } else {
      log_error(logger, "## Fallo de Handshake, devolucion desconocida");
      exit(1);
  }
}
