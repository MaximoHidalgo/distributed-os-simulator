#include "sockets.h"

//ip por defecto "127.0.0.1", puerto por defecto "4444"


//para probar funcoines de conexion
/*
int main(){
  int tipoFuncionAProbar;
  int socket;
  printf("ingresar el numero a la funcion que se quiere probar : \n");
  scanf("%d",tipoFuncionAProbar);
  switch(tipoFuncionAProbar){
    case 1:
      socket = abrir_conexion();
    break;
  }
  printf("1- funcion ...: \n");
}
*/
//=======================================================================================================
//                      FUNCIONES NECESARIA PARA LA CONEXION
struct addrinfo* traerServerInfoParaCrearSocket(char*ip_servidor, char* puertoServidor, int tipoSocketACrear){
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
      printf("Decidir si es de tipo cliente o servidor.\n");
      abort();
  }
  salidaPorExtraerInfo = getaddrinfo(ip_servidor, puertoServidor, &hints, &server_info);
  if (salidaPorExtraerInfo != 0){
    printf("Ocurrio un error en la extraccion de la informacion para la creacion del socket.\n");
    printf("Tipo de error: %s\n", gai_strerror(salidaPorExtraerInfo));
  }
  printf("extraccion de informacion para creacion de socket: EXITOSO\n");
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

//=======================================================================================================
//                      FUNCIONES DE CONEXION DEL CLIENTE

int conectar(char* puertoServidor, char* ip_servidor){
  struct addrinfo *server_info = traerServerInfoParaCrearSocket(puertoServidor, ip_servidor, SOCKET_CLIENTE);
  int socket_cliente = crearSocket(server_info);
  int resultadoConexion = connect(socket_cliente, server_info->ai_addr, server_info->ai_addrlen);
  if (resultadoConexion == -1) {
    perror("Error al conectar con el servidor");
    freeaddrinfo(server_info);
    liberarSocket(socket_cliente);
    return -1;
  }
  printf("conexion exitosa con servidor: %d\n",socket_cliente);
  freeaddrinfo(server_info);
  return socket_cliente;
}

//=======================================================================================================
//                      FUNCIONES DE CONEXION DEL SERVIDOR

int abrir_conexion(char* puerto){
  struct addrinfo *server_info = traerServerInfoParaCrearSocket(NULL,puerto, SOCKET_SERVIDOR);
  int socket_Servidor = crearSocket(server_info);
  
  int  resultadoSocket = setsockopt(socket_Servidor, SOL_SOCKET, SO_REUSEPORT, &(int){1}, sizeof(int)); 
  //permite q varios sockets se puedan binear al mismo tiempo siempre que
  //pertenesca al mismo usuario
  if (resultadoSocket == -1) {
    perror("Error al configurar el socket servidor");
    freeaddrinfo(server_info);
    liberarSocket(socket_Servidor);
    return -1;
  }

  resultadoSocket = bind(socket_Servidor, server_info->ai_addr, server_info->ai_addrlen); //asignar socket_Servidor a un puerto
  if (resultadoSocket == -1) {
    perror("Error al asignar el puerto al socket servidor");
    freeaddrinfo(server_info);
    liberarSocket(socket_Servidor);
    return -1;
  }
  
  resultadoSocket = listen(socket_Servidor, SOMAXCONN);  //asiganar socket_Servidor como modo escucha solamente
  if (resultadoSocket == -1) {
    perror("Error al poner el socket en modo escucha");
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

int recibir_paquete(int socket_conexion, int* tamanio_buffer, void* stream){
  
  int codigo_operacion;
  recv(socket_conexion, &codigo_operacion, sizeof(int), 0);
  recv(socket_conexion, tamanio_buffer, sizeof(int), 0);
  stream = malloc(*tamanio_buffer);
  recv(socket_conexion,stream,*tamanio_buffer,MSG_WAITALL); //MSG_WAITALL: Esperá hasta recibir todos los bytes que te pedí, si es posible
  return codigo_operacion;
}