#include "../includes/storage.h"

#include <utils/sockets.h>

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

static void* atender_conexion(void* arg)
{
    int socket_cliente = *(int*)arg;

    free(arg);

    printf("Cliente conectado. FD: %d\n", socket_cliente);

    char buffer[1];

    while (1)
    {
        int resultado = recv(
            socket_cliente,
            buffer,
            sizeof(buffer),
            0
        );

        if (resultado == 0)
        {
            printf("Cliente desconectado. FD: %d\n", socket_cliente);
            break;
        }

        if (resultado == -1)
        {
            perror("Error al recibir datos");
            break;
        }
    }

    liberarSocket(socket_cliente);

    return NULL;
}

void inicializar_servidor(t_storage_config* config)
{
    int socket_servidor = abrir_conexion(config->puerto_escucha);

    if (socket_servidor == -1)
    {
        fprintf(
            stderr,
            "No se pudo iniciar el servidor de Storage\n"
        );

        exit(EXIT_FAILURE);
    }

    printf(
        "Servidor de Storage escuchando en puerto %s\n",
        config->puerto_escucha
    );

    while (1)
    {
        int socket_cliente = aceptar_pedidos(socket_servidor);

        if (socket_cliente == -1)
        {
            perror("Error al aceptar conexión");
            continue;
        }

        int* socket_cliente_ptr = malloc(sizeof(int));

        if (socket_cliente_ptr == NULL)
        {
            perror(
                "No se pudo reservar memoria para la conexión"
            );

            liberarSocket(socket_cliente);
            continue;
        }

        *socket_cliente_ptr = socket_cliente;

        pthread_t hilo;

        if (pthread_create(
                &hilo,
                NULL,
                atender_conexion,
                socket_cliente_ptr
            ) != 0)
        {
            perror("No se pudo crear el hilo");

            free(socket_cliente_ptr);
            liberarSocket(socket_cliente);

            continue;
        }

        pthread_detach(hilo);
    }
}