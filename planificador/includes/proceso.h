#ifndef PROCESO
#define PROCESO


#include "utils/enum_general.h"
#include <stdint.h>
#include <commons/temporal.h>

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
} t_registroDeTiempo;

typedef struct {
  uint32_t PC; //1 //direccion de la sig instruccion
  uint32_t P0; //2
  uint32_t P1; //3
  uint32_t P2; //4
  uint32_t P3; //5
  uint32_t P4; //6
  uint32_t P5; //7
  uint32_t AX; //8
  uint32_t BX; //9
  uint32_t CX; //10
  uint32_t DX; //11
  uint32_t E1; //12
  uint32_t E2; //13
  uint32_t E3; //14
}t_contexto_ejecucion;


typedef struct {
  int id_proceso;
  int estado_proceso_actual;
  int estado_proceso_anterior;
  int prioridad_proceso;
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
} t_pcb;

void inicializar_contexto_ejecucion(t_contexto_ejecucion*);

#endif