#ifndef PROCESO
#define PROCESO


#include <utils/dominio/enum_general.h>
#include <utils/dominio/estructuras_comunes.h>
#include <stdint.h>
#include <commons/temporal.h>
#include <commons/collections/list.h>
#include <commons/collections/dictionary.h>

typedef struct {
  int cantLlamadasAlSistema; //cantidad de llamadas al sistema
  int cantPagFault; //cantidad acumulada de page fault 
  int cantTransicionesReadyToExec; //cantidad acumulada de transiciones ready a execure
}t_cantidadesDeInteres;

typedef struct {
  t_temporal* tiempo_estado_anterior;
  t_temporal* tiempo_estado_actual;
  t_temporal* tiempo_en_ejecucion;
  t_temporal* tiempo_espera_en_ready;
  t_temporal* tiempo_espera_en_new;
  int64_t acumulado_espera_ready;
  int64_t acumulado_espera_new;
  int64_t acumulado_ejecucion;
} t_registroDeTiempo;

// t_contexto_ejecucion movido a estructuras_comunes.h


typedef struct {
  int id_proceso;
  int estado_proceso_actual;
  int estado_proceso_anterior;
  int prioridad_proceso;
  double estimacion_proxima_rafaga;
}t_inf_planificacion;

// Registros del proceso unificados con el contexto de ejecucion canónico
typedef t_contexto_ejecucion t_registros;

// Informacion que necesita el so para administrar el proceso = PCB
typedef struct {
  // --- Campos Checkpoint 2 ---
  int pid;
  t_estado estado;
  int quantum;
  t_registros registros;

  // --- Campos para algoritmos (Davi) ---
  t_inf_planificacion* info_plani; //info para planificacion
  t_registroDeTiempo* times;
  int tamanioActualMemDinamica; // tamanio actual de memoria dinamica ocupada
  int tamanioMaxMemDinamica; // tamanio maximo (pico) de memoria dinamica ocupada
  t_dictionary* asignaciones_activas; // dir_logica -> int* tamanio
  t_cantidadesDeInteres* cantidadesDeDatos;
  t_contexto_ejecucion* ctx_ejeucion;
  uint32_t pagina_fault_pendiente;
  char motivo_fin[32];
} t_pcb;

// Forward declarations of t_contexto_planificador to avoid circular dependencies
typedef struct t_contexto_planificador t_contexto_planificador;

const char* estado_a_string(t_estado estado);
void cambiar_estado_pcb(t_contexto_planificador* ctx, t_pcb* pcb, t_estado nuevo_estado);

void inicializar_contexto_ejecucion(t_contexto_ejecucion*);
void establecer_motivo_fin(t_contexto_planificador* ctx, int pid, const char* motivo);
t_pcb* crear_pcb(t_contexto_planificador* ctx, int pid);
t_pcb* remover_de_cola_por_pid(t_list* cola, int pid);
t_pcb* buscar_pcb_en_cola(t_list* cola, int pid);
void ingresar_proceso_al_sistema(t_contexto_planificador* ctx, char* path);

void incrementar_syscall(t_contexto_planificador* ctx, int pid);
void incrementar_alloc(t_contexto_planificador* ctx, int pid, int tamanio);
void registrar_alloc(t_contexto_planificador* ctx, int pid, int dir_logica, int tamanio);
void registrar_free(t_contexto_planificador* ctx, int pid, int dir_logica);
void destruir_pcb(t_pcb* pcb);

#endif