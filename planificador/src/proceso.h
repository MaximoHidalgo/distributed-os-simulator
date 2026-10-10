#ifndef PROCESO
#define PROCESO


#include <utils/dominio/enum_general.h>
#include <utils/dominio/estructuras_comunes.h>
#include <stdint.h>
#include <commons/temporal.h>
#include <commons/collections/list.h>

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

typedef struct {
    uint32_t PC;
    uint32_t P0;
    uint32_t P1;
    uint32_t P2;
    uint32_t P3;
    uint32_t P4;
    uint32_t P5;
    uint32_t AX;
    uint32_t BX;
    uint32_t CX;
    uint32_t DX;
    uint32_t E1;
    uint32_t E2;
    uint32_t E3;
} t_registros;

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
  int tamanioMaxMemDinamica; //tamanio maximo de memoria dinamica
  t_cantidadesDeInteres* cantidadesDeDatos;
  t_contexto_ejecucion* ctx_ejeucion;
  uint32_t pagina_fault_pendiente;
} t_pcb;

// Forward declarations of t_contexto_planificador to avoid circular dependencies
typedef struct t_contexto_planificador t_contexto_planificador;

void inicializar_contexto_ejecucion(t_contexto_ejecucion*);

t_pcb* crear_pcb(t_contexto_planificador* ctx, int pid);
t_pcb* remover_de_cola_por_pid(t_list* cola, int pid);
t_pcb* buscar_pcb_en_cola(t_list* cola, int pid);
void ingresar_proceso_al_sistema(t_contexto_planificador* ctx, char* path);
int obtener_core_libre(t_contexto_planificador* ctx);
void incrementar_syscall(t_contexto_planificador* ctx, int pid);
void incrementar_alloc(t_contexto_planificador* ctx, int pid, int tamanio);

#endif