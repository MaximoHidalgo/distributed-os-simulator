#include "planificador_init.h"
#include "planificador_server.h"

void inicializar_entorno_planificador(t_contexto_planificador* ctx, char* config_path) {
    validar_y_cargar_configuracion(ctx, config_path);

    for (int i = 0; i < 10; i++) {
        ctx->socket_cores[i] = -1;
        ctx->core_libre[i] = true;
    }
    pthread_mutex_init(&ctx->m_cores, NULL);

    ctx->cola_new = list_create();
    ctx->cola_ready = list_create();
    ctx->cola_exec = list_create();
    ctx->cola_blocked = list_create();
    ctx->cola_exit = list_create();

    pthread_mutex_init(&ctx->m_new, NULL);
    pthread_mutex_init(&ctx->m_ready, NULL);
    pthread_mutex_init(&ctx->m_exec, NULL);
    pthread_mutex_init(&ctx->m_blocked, NULL);
    pthread_mutex_init(&ctx->m_exit, NULL);
    pthread_mutex_init(&ctx->m_cores, NULL);
    pthread_mutex_init(&ctx->m_placa_sync, NULL);
    pthread_mutex_init(&ctx->m_storage_sync, NULL);

   pthread_cond_init(&ctx->cond_hilos_ready, NULL);
   sem_init(&ctx->sem_cores_libres, 0, 0);
   sem_init(&ctx->sem_multiprogramacion, 0, ctx->grado_multiprogramacion);
   sem_init(&ctx->sem_new_jobs, 0, 0);

   ctx->cola_loader = list_create();
   ctx->cola_labeler = list_create();
   ctx->cola_logger = list_create();
   pthread_mutex_init(&ctx->m_loader, NULL);
   pthread_mutex_init(&ctx->m_labeler, NULL);
   pthread_mutex_init(&ctx->m_logger, NULL);
   sem_init(&ctx->sem_loader, 0, 0);
   sem_init(&ctx->sem_labeler, 0, 0);
   sem_init(&ctx->sem_logger, 0, 0);
}

void planificador_cargar_configuracion(t_contexto_planificador* ctx, int argc,char* config_path){
  if (argc < 2) return;
  inicializar_entorno_planificador(ctx,config_path);
  conectar_con_servidores(ctx);
  
  pthread_t thread_placa;
  pthread_create(&thread_placa, NULL, hilo_escuchar_placa, ctx);
  pthread_detach(thread_placa);
}

void validar_y_cargar_configuracion(t_contexto_planificador* ctx, char* config_path) {
    ctx->config = config_create(config_path);
    if (ctx->config == NULL) {
        printf("Error: No se encontró archivo de configuración.\n");
        exit(EXIT_FAILURE);
    }
    
    char* level_log = "INFO";
    if (config_has_property(ctx->config, "LOG_LEVEL")) {
        level_log = config_get_string_value(ctx->config, "LOG_LEVEL");
    }
    ctx->logger = log_create("PLANIFICADOR.log", "PLANIFICADOR", 1, log_level_from_string(level_log));

    if (!config_has_property(ctx->config, "ALGORITMO_PLANIFICACION") ||
        !config_has_property(ctx->config, "RR_QUANTUM") ||
        !config_has_property(ctx->config, "HRRN_ALFA") ||
        !config_has_property(ctx->config, "ESTIMACION_INICIAL") ||
        !config_has_property(ctx->config, "GRADO_MULTIPROGRAMACION") ||
        !config_has_property(ctx->config, "IP_PLACA") ||
        !config_has_property(ctx->config, "PUERTO_PLACA") ||
        !config_has_property(ctx->config, "IP_STORAGE") ||
        !config_has_property(ctx->config, "PUERTO_STORAGE") ||
        !config_has_property(ctx->config, "PATH_DATOS") ||
        !config_has_property(ctx->config, "RETARDO_LOADER") ||
        !config_has_property(ctx->config, "PATH_REPORTES") ||
        !config_has_property(ctx->config, "PUERTO_ESCUCHA")) {
        
        log_error(ctx->logger, "Error: Faltan claves criticas en el archivo de configuracion del Planificador.");
        log_destroy(ctx->logger);
        config_destroy(ctx->config);
        exit(EXIT_FAILURE);
    }

    ctx->algoritmo_planificacion = config_get_string_value(ctx->config, "ALGORITMO_PLANIFICACION");
    ctx->quantum = config_get_int_value(ctx->config, "RR_QUANTUM");
    ctx->hrrn_alfa = config_get_double_value(ctx->config, "HRRN_ALFA");
    ctx->estimacion_inicial = config_get_double_value(ctx->config, "ESTIMACION_INICIAL");
    ctx->grado_multiprogramacion = config_get_int_value(ctx->config, "GRADO_MULTIPROGRAMACION");
}