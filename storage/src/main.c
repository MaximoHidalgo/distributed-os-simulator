#include "../includes/config.h"
#include "../includes/storage.h"

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        printf("Uso: %s <Archivo Config>\n", argv[0]);
        return EXIT_FAILURE;
    }

    t_storage_config* config = cargar_configuracion(argv[1]);

    if (config == NULL)
    {
        printf("No se pudo cargar la configuración\n");
        return EXIT_FAILURE;
    }

    inicializar_servidor(config);

    destruir_configuracion(config);

    return EXIT_SUCCESS;
}