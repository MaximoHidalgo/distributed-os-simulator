#include "planificador_init.h"
#include "planificador_server.h"
#include "planificador_sched.h"

void prepararPlanificador(t_contexto_planificador* ctx, int argc, char* pathConfig){
    validarArgumentos(argc);
    inicializarEstructurasDeControl(ctx,pathConfig);
    conectarseAServidores(ctx,ctx->config, ctx->logger);
}

void validarArgumentos(int argc){
    switch (argc)
    {
    case 1:
        perror("Error: Solo se ingreso el nombre del ejecutable\n");
        abort();
        break;
    case 2:
        perror("Error: Solo se ingreso el nombre del ejecutable y un parametro\n");
        abort();
        break;
    case 3:
        printf("Ingreso la cantidad de argumentos correcta.\n");
        break;
    default:
        perror("Error: Cantidad incorrecta de argumentos\n");
        perror("Forma correcta: nombrePrograma pathDelConfig pathDelCodigo\n");
        abort();
        break;
    }
}

void iniciarPlanificador(t_contexto_planificador *ctx, char *codigoPath) {
    iniciar_hilos_planificadores(ctx);

    if (codigoPath != NULL) {
        ingresar_proceso_al_sistema(ctx, codigoPath);
    }

    iniciar_servidor_planificador(ctx);
};

// --------------------------------------------------------------------------------------------
void inicializarEstructurasDeControl(t_contexto_planificador* ctx,char* pathConfig){
    cargarConfiguracion(ctx, pathConfig);
    cargarLogger(ctx);
    iniciarlizarSemaforos(ctx);
    for (int i = 0; i < 10; i++) {
        ctx->socket_cores[i] = -1;
        ctx->core_libre[i] = false;
        ctx->core_pid[i] = -1;
    }
    pthread_cond_init(&ctx->cond_hilos_ready, NULL); //nose para que sirve
    inicializarListas(ctx);
}

// --------------------------------------------------------------------------------------------
t_config* crearConfig(char* pathConfig){
    t_config* config = config_create(pathConfig);
    if (config == NULL) {
        perror("Error: No se encontró archivo de configuración.\n");
        exit(EXIT_FAILURE);
    }
    return config;
}   
// --------------------------------------------------------------------------------------------
void validarConfig(t_config* config){
    if ((!config_has_property(config, "ALGORITMO_PLANIFICACION") ||
        !config_has_property(config, "RR_QUANTUM") ||
        !config_has_property(config, "HRRN_ALFA") ||
        !config_has_property(config, "ESTIMACION_INICIAL") ||
        !config_has_property(config, "GRADO_MULTIPROGRAMACION") ||
        !config_has_property(config, "IP_PLACA") ||
        !config_has_property(config, "PUERTO_PLACA") ||
        !config_has_property(config, "IP_STORAGE") ||
        !config_has_property(config, "PUERTO_STORAGE") ||
        !config_has_property(config, "PATH_DATOS") ||
        !config_has_property(config, "RETARDO_LOADER") ||
        !config_has_property(config, "PATH_REPORTES") ||
        !config_has_property(config, "PUERTO_ESCUCHA")) && (
        !config_has_property(config, "LOG_LEVEL"))
    ) {
        config_destroy(config);
        perror("ERROR: Faltan claves criticas en el archivo de configuracion del Planificador\n");
        exit(EXIT_FAILURE);
    }
}
// --------------------------------------------------------------------------------------------
t_log* crearLogger(char* nivelLog){
    t_log* logger = log_create("PLANIFICADOR.log", "PLANIFICADOR", 1, log_level_from_string(nivelLog));
    if(logger==NULL){
        perror("Error: No se pudo crear el logger.\n");
        log_destroy(logger);
    }
    return logger; 
}
// --------------------------------------------------------------------------------------------
void cargarConfiguracion(t_contexto_planificador* ctx, char* pathConfig){
    ctx->config = crearConfig(pathConfig);
    validarConfig(ctx->config);    
    ctx->algoritmo_planificacion = config_get_string_value(ctx->config, "ALGORITMO_PLANIFICACION");
    ctx->quantum = config_get_int_value(ctx->config, "RR_QUANTUM");
    ctx->hrrn_alfa = config_get_double_value(ctx->config, "HRRN_ALFA");
    ctx->estimacion_inicial = config_get_double_value(ctx->config, "ESTIMACION_INICIAL");
    ctx->grado_multiprogramacion = config_get_int_value(ctx->config, "GRADO_MULTIPROGRAMACION");    
}
// --------------------------------------------------------------------------------------------
void cargarLogger(t_contexto_planificador* ctx){
    char* level_log = config_get_string_value(ctx->config, "LOG_LEVEL");
    ctx->logger = crearLogger(level_log);
}
// --------------------------------------------------------------------------------------------
void iniciarlizarSemaforos(t_contexto_planificador* ctx){
    pthread_mutex_init(&ctx->m_new, NULL);
    pthread_mutex_init(&ctx->m_ready, NULL);
    pthread_mutex_init(&ctx->m_exec, NULL);
    pthread_mutex_init(&ctx->m_blocked, NULL);
    pthread_mutex_init(&ctx->m_exit, NULL);
    pthread_mutex_init(&ctx->m_cores, NULL);
    pthread_mutex_init(&ctx->m_placa_sync, NULL);
    pthread_mutex_init(&ctx->m_storage_sync, NULL);
    pthread_mutex_init(&ctx->m_loader, NULL);
    pthread_mutex_init(&ctx->m_labeler, NULL);
    pthread_mutex_init(&ctx->m_logger, NULL);
    sem_init(&ctx->sem_loader, 0, 0);
    sem_init(&ctx->sem_labeler, 0, 0);
    sem_init(&ctx->sem_logger, 0, 0);    
    sem_init(&ctx->sem_cores_libres, 0, 0);
    sem_init(&ctx->sem_multiprogramacion, 0, ctx->grado_multiprogramacion);
    sem_init(&ctx->sem_new_jobs, 0, 0);
}
// --------------------------------------------------------------------------------------------
void inicializarListas(t_contexto_planificador* ctx){
    ctx->cola_new = list_create();
    ctx->cola_ready = list_create();
    ctx->cola_exec = list_create();
    ctx->cola_blocked = list_create();
    ctx->cola_exit = list_create();

    ctx->cola_loader = list_create();
    ctx->cola_labeler = list_create();
    ctx->cola_logger = list_create();
}
