#include "planificador_init.h"
#include "planificador_server.h"
#include "planificador_sched.h"
#include <sys/socket.h>
#include <unistd.h>

void prepararPlanificador(t_contexto_planificador* ctx, int argc, char* pathConfig){
    ctx->ejecutando = 1;
    ctx->socket_servidor = -1;
    ctx->socket_placa = -1;
    ctx->socket_storage = -1;
    validarArgumentos(argc);
    inicializarConfiguracion(ctx,pathConfig);
    conectarseAServidores(ctx,ctx->config, ctx->logger);
    iniciarlizarControladoresDeSincronizacion(ctx);
    inicializarListas(ctx);
}

static void destruir_syscall_args(void* elem) {
    t_syscall_args* args = (t_syscall_args*)elem;
    if (args == NULL) return;
    free(args->param);
    if (args->fisicas != NULL) {
        list_destroy_and_destroy_elements(args->fisicas, free);
    }
    free(args);
}

void finalizarPlanificador(t_contexto_planificador* ctx) {
    if (ctx == NULL) return;

    ctx->ejecutando = 0;

    // Despertar hilos trabajadores bloqueados en condvar o semáforos
    pthread_mutex_lock(&ctx->m_ready);
    pthread_cond_broadcast(&ctx->cond_hilos_ready);
    pthread_mutex_unlock(&ctx->m_ready);

    sem_post(&ctx->sem_cores_libres);
    sem_post(&ctx->sem_new_jobs);
    sem_post(&ctx->sem_multiprogramacion);
    sem_post(&ctx->sem_loader);
    sem_post(&ctx->sem_labeler);
    sem_post(&ctx->sem_logger);

    if (ctx->hilos_planificadores_activos) {
        pthread_join(ctx->th_corto_plazo, NULL);
        pthread_join(ctx->th_largo_plazo, NULL);
        ctx->hilos_planificadores_activos = false;
    }

    if (ctx->hilos_servicios_activos) {
        pthread_join(ctx->th_loader, NULL);
        pthread_join(ctx->th_labeler, NULL);
        pthread_join(ctx->th_logger, NULL);
        ctx->hilos_servicios_activos = false;
    }

    if (ctx->socket_servidor != -1) {
        liberarSocket(ctx->socket_servidor);
        ctx->socket_servidor = -1;
    }

    // Cerrar conexiones activas con Cores para que los hilos atender_core salgan limpiamente
    if (ctx->cores != NULL) {
        pthread_mutex_lock(&ctx->m_cores);
        for (int i = 0; i < list_size(ctx->cores); i++) {
            t_core* c = list_get(ctx->cores, i);
            if (c != NULL && c->socket != -1) {
                shutdown(c->socket, SHUT_RDWR);
            }
        }
        pthread_mutex_unlock(&ctx->m_cores);
        usleep(150000);
    }

    if (ctx->socket_placa != -1) {
        liberarSocket(ctx->socket_placa);
        ctx->socket_placa = -1;
    }
    if (ctx->socket_storage != -1) {
        liberarSocket(ctx->socket_storage);
        ctx->socket_storage = -1;
    }

    if (ctx->cola_new)     { list_destroy_and_destroy_elements(ctx->cola_new, (void*)destruir_pcb); ctx->cola_new = NULL; }
    if (ctx->cola_ready)   { list_destroy_and_destroy_elements(ctx->cola_ready, (void*)destruir_pcb); ctx->cola_ready = NULL; }
    if (ctx->cola_exec)    { list_destroy_and_destroy_elements(ctx->cola_exec, (void*)destruir_pcb); ctx->cola_exec = NULL; }
    if (ctx->cola_blocked) { list_destroy_and_destroy_elements(ctx->cola_blocked, (void*)destruir_pcb); ctx->cola_blocked = NULL; }
    if (ctx->cola_exit)    { list_destroy_and_destroy_elements(ctx->cola_exit, (void*)destruir_pcb); ctx->cola_exit = NULL; }

    if (ctx->cola_loader)  { list_destroy_and_destroy_elements(ctx->cola_loader, destruir_syscall_args); ctx->cola_loader = NULL; }
    if (ctx->cola_labeler) { list_destroy_and_destroy_elements(ctx->cola_labeler, destruir_syscall_args); ctx->cola_labeler = NULL; }
    if (ctx->cola_logger)  { list_destroy_and_destroy_elements(ctx->cola_logger, destruir_syscall_args); ctx->cola_logger = NULL; }
    if (ctx->cores)        { list_destroy_and_destroy_elements(ctx->cores, free); ctx->cores = NULL; }

    pthread_cond_destroy(&ctx->cond_hilos_ready);
    pthread_mutex_destroy(&ctx->m_new);
    pthread_mutex_destroy(&ctx->m_ready);
    pthread_mutex_destroy(&ctx->m_exec);
    pthread_mutex_destroy(&ctx->m_blocked);
    pthread_mutex_destroy(&ctx->m_exit);
    pthread_mutex_destroy(&ctx->m_cores);
    pthread_mutex_destroy(&ctx->m_placa_sync);
    pthread_mutex_destroy(&ctx->m_storage_sync);
    pthread_mutex_destroy(&ctx->m_loader);
    pthread_mutex_destroy(&ctx->m_labeler);
    pthread_mutex_destroy(&ctx->m_logger);

    sem_destroy(&ctx->sem_loader);
    sem_destroy(&ctx->sem_labeler);
    sem_destroy(&ctx->sem_logger);
    sem_destroy(&ctx->sem_cores_libres);
    sem_destroy(&ctx->sem_multiprogramacion);
    sem_destroy(&ctx->sem_new_jobs);

    if (ctx->logger != NULL) { log_destroy(ctx->logger); ctx->logger = NULL; }
    if (ctx->config != NULL) { config_destroy(ctx->config); ctx->config = NULL; }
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
void inicializarConfiguracion(t_contexto_planificador* ctx,char* pathConfig){
    cargarConfiguracion(ctx, pathConfig);
    cargarLogger(ctx);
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
    if (!config_has_property(config, "ALGORITMO_PLANIFICACION") ||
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
        !config_has_property(config, "PUERTO_ESCUCHA") ||
        !config_has_property(config, "LOG_LEVEL")
    ) {
        config_destroy(config);
        perror("ERROR: Faltan claves criticas en el archivo de configuracion del Planificador\n");
        exit(EXIT_FAILURE);
    }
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
t_log* crearLogger(char* nivelLog){
    t_log* logger = log_create("PLANIFICADOR.log", "PLANIFICADOR", 1, log_level_from_string(nivelLog));
    if(logger==NULL){
        perror("Error: No se pudo crear el logger.\n");
        exit(EXIT_FAILURE);
    }
    return logger; 
}
// --------------------------------------------------------------------------------------------
void cargarLogger(t_contexto_planificador* ctx){
    char* level_log = config_get_string_value(ctx->config, "LOG_LEVEL");
    ctx->logger = crearLogger(level_log);
}
// --------------------------------------------------------------------------------------------
void iniciarlizarControladoresDeSincronizacion(t_contexto_planificador* ctx){
    pthread_cond_init(&ctx->cond_hilos_ready, NULL); //nose para que sirve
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
    ctx->cores = list_create();
}
