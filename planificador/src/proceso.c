#include "proceso.h"
//orden de prioridad:
// 0 : clocks
// 1 : interrupciones io
// 2 : proceso de new 
void crear_proceso(t_pcb* proceso_nuevo, int id_proceso){
  proceso_nuevo->cantidadesDeDatos->cantLlamadasAlSistema = 0;
  proceso_nuevo->cantidadesDeDatos->cantPagFault = 0;
  proceso_nuevo->cantidadesDeDatos->cantTransicionesReadyToExec= 0;
  inicializar_contexto_ejecucion(proceso_nuevo->ctx_ejeucion);
  proceso_nuevo->info_plani->estado_proceso_actual = ESTADO_NEW;
  proceso_nuevo->info_plani->estado_proceso_anterior = SIN_ESTADO;
  proceso_nuevo->info_plani->id_proceso = id_proceso;
  proceso_nuevo->info_plani->prioridad_proceso = 2; 
  proceso_nuevo->tamanioMaxMemDinamica = 0;
  proceso_nuevo->times->tiempo_en_ejecucion = temporal_create(); //proceso nuevo no esta ejecutando
  temporal_stop(proceso_nuevo->times->tiempo_en_ejecucion);
  proceso_nuevo->times->tiempo_espera_en_ready = temporal_create(); //proceso nuevo esta esperando en ready
  temporal_stop(proceso_nuevo->times->tiempo_espera_en_ready);
  proceso_nuevo->times->tiempo_espera_en_new = temporal_create(); //proceso nuevo esta en new
  proceso_nuevo->times->tiempo_estado_actual = temporal_create(); //tiempo transcurriendo
  proceso_nuevo->times->tiempo_estado_anterior = temporal_create();
  temporal_stop(proceso_nuevo->times->tiempo_estado_anterior); //tiempo de creacion
  proceso_nuevo->times->acumulado_espera_ready = 0;
  proceso_nuevo->times->acumulado_espera_new = 0;
  proceso_nuevo->times->acumulado_ejecucion = 0;
}

void inicializar_contexto_ejecucion(t_contexto_ejecucion* ctx_ejecucion){
  ctx_ejecucion-> PC = 0; //1 //direccion de la sig instruccion
  ctx_ejecucion-> P0 = 0; //2
  ctx_ejecucion-> P1 = 0; //3
  ctx_ejecucion-> P2 = 0; //4
  ctx_ejecucion-> P3 = 0; //5
  ctx_ejecucion-> P4 = 0; //6
  ctx_ejecucion-> P5 = 0; //7
  ctx_ejecucion-> AX = 0; //8
  ctx_ejecucion-> BX = 0; //9
  ctx_ejecucion-> CX = 0; //10
  ctx_ejecucion-> DX = 0; //11
  ctx_ejecucion-> E1 = 0; //12
  ctx_ejecucion-> E2 = 0; //13
  ctx_ejecucion-> E3 = 0; //14
}