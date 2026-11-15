#include "../sockets/sockets.h"

//=======================================================================================================
//                      FUNCIONES NECESARIAS PARA LA CONEXION
struct addrinfo* traerServerInfoParaCrearSocket(char* ip_servidor, char* puertoServidor, int tipoSocketACrear){
  int salidaPorExtraerInfo;
  struct addrinfo hints, *server_info;

  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  
  switch(tipoSocketACrear){
    case SOCKET_CLIENTE:
      break;
    case SOCKET_SERVIDOR:
      hints.ai_flags = AI_PASSIVE;
      break;
    default:
      printf("Solicitud de tipo socket desconocido.\n");
      abort();
  }
  salidaPorExtraerInfo = getaddrinfo(ip_servidor, puertoServidor, &hints, &server_info);
  if (salidaPorExtraerInfo != 0){
    printf("Ocurrio un error en la extraccion de la informacion para la creacion del socket: %s\n", gai_strerror(salidaPorExtraerInfo));
  }
  return server_info;
}

int crearSocket(struct addrinfo *server_info){
  int socket_conexion = socket(server_info->ai_family,
                          server_info->ai_socktype,
                          server_info->ai_protocol);
  if (socket_conexion == -1) {
    perror("Error al crear el socket");
    abort();
  }
  return socket_conexion;
}

void liberarSocket(int socket){
  close(socket);
}

bool esConexionExitosa(int socket_conexion) {
    return socket_conexion != -1;
}

//=======================================================================================================
//                      FUNCIONES DE CONEXION DEL CLIENTE

int conectar(char* ip_servidor, char* puertoServidor){
  struct addrinfo *server_info = traerServerInfoParaCrearSocket(ip_servidor, puertoServidor, SOCKET_CLIENTE);
  int socket_cliente = crearSocket(server_info);
  int resultadoConexion = connect(socket_cliente, server_info->ai_addr, server_info->ai_addrlen);
  if (resultadoConexion == -1) {
    freeaddrinfo(server_info);
    liberarSocket(socket_cliente);
    perror("Error en el intento de conexion con servidor");
    return -1;
  }
  freeaddrinfo(server_info);
  return socket_cliente;
}

//=======================================================================================================
//                      FUNCIONES DE CONEXION DEL SERVIDOR

int abrir_conexion(char* puerto){
  struct addrinfo *server_info = traerServerInfoParaCrearSocket(NULL, puerto, SOCKET_SERVIDOR);
  int socket_Servidor = crearSocket(server_info);
  
  int  resultadoSocket = setsockopt(socket_Servidor, SOL_SOCKET, SO_REUSEPORT, &(int){1}, sizeof(int)); 
  if (resultadoSocket == -1) {
    freeaddrinfo(server_info);
    liberarSocket(socket_Servidor);
    return -1;
  }

  resultadoSocket = bind(socket_Servidor, server_info->ai_addr, server_info->ai_addrlen);
  if (resultadoSocket == -1) {
    freeaddrinfo(server_info);
    liberarSocket(socket_Servidor);
    return -1;
  }
  
  resultadoSocket = listen(socket_Servidor, SOMAXCONN); 
  if (resultadoSocket == -1) {
    freeaddrinfo(server_info);
    liberarSocket(socket_Servidor);
    return -1;
  }
  
  freeaddrinfo(server_info);
  return socket_Servidor;
}

int aceptar_pedidos(int socket_servidor){
  int socket_conexion_con_cliente = accept(socket_servidor, NULL, NULL);
  return socket_conexion_con_cliente;
}

//=======================================================================================================
//                      FUNCIONES UTILES PARA LA COMUNICACION

int recibir_operacion(int socket_cliente)
{
	int cod_op;
	if(recv(socket_cliente, &cod_op, sizeof(int), MSG_WAITALL) > 0)
		return cod_op;
	else
	{
		close(socket_cliente);
		return -1;
	}
}

t_buffer* recibir_buffer(int socket_cliente)
{
	t_buffer* buffer = buffer_create();

	if (recv(socket_cliente, &(buffer->size), sizeof(int), MSG_WAITALL) <= 0) {
		buffer->size = 0;
		buffer->stream = NULL;
		return buffer;
	}

	if (buffer->size > 0) {
		buffer->stream = malloc(buffer->size);
		recv(socket_cliente, buffer->stream, buffer->size, MSG_WAITALL);
	} else {
		buffer->stream = NULL;
	}

	return buffer;
}

void enviar_paquete(int socket_conexion, int op_code, t_buffer* payload) {
    t_buffer* to_send = buffer_create();
    
    buffer_add_int(to_send, op_code);
    
    if (payload != NULL) {
        buffer_add_int(to_send, payload->size);
        buffer_add(to_send, payload->stream, payload->size);
    } else {
        buffer_add_int(to_send, 0);
    }

    send(socket_conexion, to_send->stream, to_send->size, 0);
    buffer_destroy(to_send);
}

void enviar_codigo(int socket_conexion, int codigo) {
    send(socket_conexion, &codigo, sizeof(int), 0);
}