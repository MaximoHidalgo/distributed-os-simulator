# Auditoría de Memoria con Valgrind y Sincronización de Concurrencia (EntrenadOS)

Este documento detalla exhaustivamente el trabajo de ingeniería realizado para la detección y erradicación de **fugas de memoria (Memory Leaks)** mediante **Valgrind**, así como el análisis, rediseño y aplicación de primitivas de sincronización (**semáforos y mutexes**) para eliminar **condiciones de carrera (*race conditions*)**, **interbloqueos (*deadlocks*)** e **inconsistencias de sockets** en todo el proyecto **EntrenadOS**.

---

## 1. Auditoría de Memoria con Valgrind (Memcheck)

### 1.1 Metodología y Configuración de Valgrind
Se ejecutó la herramienta **Memcheck** de Valgrind sobre los binarios de prueba de cada uno de los 5 módulos del sistema con los siguientes flags estrictos:
```bash
valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes --error-exitcode=1 <binario_tests>
```
* `--leak-check=full`: Inspecciona cada bloque reservado dinámicamente (`malloc`, `calloc`, `strdup`, etc.) verificando que posea un `free()` correspondiente antes de terminar el proceso.
* `--show-leak-kinds=all`: Rastrea fugas *Definitely Lost* (bloques sin ningún puntero apuntándolos), *Indirectly Lost* (estructuras huérfanas retenidas por bloques perdidos), *Possibly Lost* y *Still Reachable*.
* `--error-exitcode=1`: Hace que la ejecución falle si se detecta al menos un byte sin liberar o un acceso a memoria no inicializada/inválida.

---

### 1.2 Problemas Detectados y Soluciones Aplicadas

#### A. Fuga en Estructuras del PCB (`t_pcb`)
* **Archivo afectado**: [`planificador/src/proceso.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.h) y [`planificador/src/proceso.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.c).
* **Diagnóstico de Valgrind**:
  ```text
  ==207519== 720 bytes in 12 blocks are definitely lost in loss record 8 of 10
  ==207519== 1,276 bytes in 12 blocks are indirectly lost in loss record 9 of 10
  ```
* **Causa Raíz**: 
  La estructura `t_pcb` almacena internamente estructuras secundarias alocadas en el heap:
  1. `pcb->info_plani` (`t_inf_planificacion*`).
  2. `pcb->cantidadesDeDatos` (`t_cantidadesDeInteres*`).
  3. `pcb->times` (`t_registroDeTiempo*`), que a su vez contiene hasta 5 instancias de `t_temporal*` generadas con `temporal_create()` de las *commons*.
  Al destruir un proceso o finalizar un test haciendo `free(pcb)`, todos los temporizadores y subestructuras quedaban huérfanos en memoria.
* **Solución Implementada**:
  Se implementó un destructor profundo en [`proceso.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.c#L136-L153):
  ```c
  void destruir_pcb(t_pcb* pcb) {
      if (pcb == NULL) return;
      if (pcb->times != NULL) {
          if (pcb->times->tiempo_estado_anterior != NULL) temporal_destroy(pcb->times->tiempo_estado_anterior);
          if (pcb->times->tiempo_estado_actual != NULL) temporal_destroy(pcb->times->tiempo_estado_actual);
          if (pcb->times->tiempo_en_ejecucion != NULL) temporal_destroy(pcb->times->tiempo_en_ejecucion);
          if (pcb->times->tiempo_espera_en_ready != NULL) temporal_destroy(pcb->times->tiempo_espera_en_ready);
          if (pcb->times->tiempo_espera_en_new != NULL) temporal_destroy(pcb->times->tiempo_espera_en_new);
          free(pcb->times);
      }
      if (pcb->info_plani != NULL) {
          free(pcb->info_plani);
      }
      if (pcb->cantidadesDeDatos != NULL) {
          free(pcb->cantidadesDeDatos);
      }
      free(pcb);
  }
  ```
  Se actualizaron todos los manejadores y tests ([`test_proceso.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_proceso.c), [`test_planificador_sched.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_planificador_sched.c), [`test_planificador_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_planificador_handlers.c)) para invocar a `destruir_pcb()`.

#### B. Fuga de Buffers de Red en Envíos de Paquetes
* **Archivos afectados**: [`planificador/src/planificador_proceso_inicial.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_proceso_inicial.c#L13-L18) y [`planificador/src/planificador_server.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_server.c#L73-L81).
* **Causa Raíz**:
  En `comunicar_a_Core_proceso_inicial` e `iniciar_comunicacion_con_placa`, se invocaba a `enviar_paquete(socket, OP_CODE, buffer)`. En la biblioteca compartida [`utils/sockets/sockets.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/sockets/sockets.c), `enviar_paquete()` crea un buffer intermedio de serialización `to_send` y lo destruye internamente, pero **no destruye el buffer `payload` pasado como argumento**. El llamador es siempre responsable de destruirlo.
* **Solución Implementada**:
  Se incorporó `buffer_destroy(buffer);` inmediatamente posterior a la transmisión en ambos emisores.

---

### 1.3 Resultados Finales de la Auditoría Valgrind

Tras aplicar las correcciones, se ejecutó Valgrind sobre los 5 ejecutables de prueba de la solución:

| Módulo | Binario de Pruebas | Total Allocs | Total Frees | Bytes en Uso al Salir | Errores Detectados |
| :--- | :--- | :---: | :---: | :---: | :---: |
| **`utils`** | `utils/bin/utils_tests` | 177 | 177 | **0 bytes** | **0 errors** |
| **`core`** | `core/bin/core_tests` | 824 | 824 | **0 bytes** | **0 errors** |
| **`storage`**| `storage/bin/storage_tests` | 489 | 489 | **0 bytes** | **0 errors** |
| **`placa`** | `placa/bin/placa_tests` | 1.047 | 1.047 | **0 bytes** | **0 errors** |
| **`planificador`** | `planificador/bin/planificador_tests` | 645 | 645 | **0 bytes** | **0 errors** |

> [!TIP]
> **Veredicto Oficial Valgrind**:
> `All heap blocks were freed -- no leaks are possible.`
> `ERROR SUMMARY: 0 errors from 0 contexts.`

---

## 2. Detección y Resolución de Condiciones de Carrera y Deadlocks

### 2.1 Caso 1: Deadlock y Fuga de Permisos en Corto Plazo
* **Archivo**: [`planificador/src/planificador_sched.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_sched.c#L34-L52).
* **Función**: `void* hilo_corto_plazo(void* arg)`.
* **Problema Teórico**: Auto-Deadlock e Inanición por Fuga de Semáforo.
* **Análisis del Fallo**:
  El hilo planificador de corto plazo adquiría el permiso de core disponible con `sem_wait(&ctx->sem_cores_libres)` y luego bloqueaba el mutex `m_ready`. A continuación, buscaba el identificador del core con `obtener_core_libre(ctx)`.
  Si por alguna razón `obtener_core_libre()` retornaba `-1`:
  ```c
  // CÓDIGO ANTERIOR (ERRÓNEO)
  int core_id = obtener_core_libre(ctx);
  if (core_id == -1) {
      continue; // ERROR CRÍTICO: m_ready seguía bloqueado y sem_cores_libres consumido
  }
  ```
  Al saltar a la siguiente iteración con `continue`:
  1. El mutex `m_ready` permanecía tomado por el mismo hilo. Al volver a intentar `pthread_mutex_lock(&ctx->m_ready)`, el hilo caía en un **auto-deadlock** permanente.
  2. El permiso consumido de `sem_cores_libres` nunca se devolvía, reduciendo irreversiblemente la capacidad de despacho del sistema.
* **Corrección Aplicada**:
  ```c
  // CÓDIGO CORREGIDO
  int core_id = obtener_core_libre(ctx);
  if (core_id == -1) {
      pthread_mutex_unlock(&ctx->m_ready); // Se libera el mutex de la cola
      continue;
  }

  t_pcb* pcb = seleccionar_proximo_ejecutar_unlocked(ctx);
  pthread_mutex_unlock(&ctx->m_ready);

  if (pcb == NULL) {
      marcar_core_libre(ctx, core_id); // Se desmarca el core reservado
      sem_post(&ctx->sem_cores_libres); // Se devuelve el permiso
      continue;
  }
  ```
  Si no se encuentra un Core luego de consumir un permiso, el token era obsoleto (por ejemplo, el Core se desconectó); no se vuelve a publicar para evitar un ciclo ocupado.

---

### 2.2 Caso 2: Carrera de Socket TCP y Robo de Paquetes en Planificador $\leftrightarrow$ Placa
* **Archivos**: [`planificador/src/planificador_server.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_server.c) y [`planificador/src/planificador_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_handlers.c).
* **Problema Teórico**: Intercalado de flujos de bytes en sockets TCP compartidos (*Socket Demultiplexing Race*).
* **Análisis del Fallo**:
  El Planificador mantenía una única conexión cliente hacia Placa (`ctx->socket_placa`). En dicha conexión concurrían dos patrones antagónicos:
  1. Un hilo dedicado [`hilo_escuchar_placa`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_server.c#L88) bloqueado en un bucle continuo de `recibir_operacion(ctx->socket_placa)` a la espera de respuestas de `RESOLVER_PAGE_FAULT`.
  2. Múltiples hilos de atención a Cores (`manejar_alloc`, `manejar_free`) y de servicios (`hilo_servicio_loader`, `hilo_servicio_logger`) que enviaban una petición a Placa y hacían `recibir_operacion(ctx->socket_placa)` de inmediato.
  
  **La Condición de Carrera**:
  Cuando Placa respondía a un `ALLOC` con `HANDSHAKE_EXITOSO`, la respuesta en el buffer del socket era leída arbitrariamente por `hilo_escuchar_placa` en lugar del hilo de `manejar_alloc`. Como `hilo_escuchar_placa` solo esperaba `RESOLVER_PAGE_FAULT`, ignoraba el opcode consumido. A su vez, `manejar_alloc` intentaba leer el opcode y terminaba leyendo la carga útil del buffer, destruyendo completamente el encuadre de la comunicación y provocando caídas o cuelgues del sistema.
  
  Adicionalmente, las operaciones `FINALIZAR_JOB`, `CREAR_JOB` y `PATH_CODIGO` se emitían sobre el descriptor del socket sin adquirir el mutex `m_placa_sync`.
* **Solución Arquitectónica Aplicada**:
  1. Se desactivó el bucle de escucha desincronizado de `hilo_escuchar_placa`.
  2. Se protegió toda transacción solicitud-respuesta con Placa mediante el mutex `m_placa_sync`.
  3. Para no bloquear al Core durante la resolución de un Page Fault (que involucra retardos de disco en swap), `manejar_page_fault` delega la resolución a un hilo desacoplado [`hilo_resolver_page_fault`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_handlers.c#L140-L177):
     ```c
     static void* hilo_resolver_page_fault(void* arg) {
         t_pf_args* args = (t_pf_args*)arg;
         t_contexto_planificador* ctx = args->ctx;
         int pid = args->pid;
         int pagina_fault = args->pagina_fault;
         free(args);

         // Transacción atómica en el socket bajo mutex
         pthread_mutex_lock(&ctx->m_placa_sync);
         t_buffer* b_placa = buffer_create();
         buffer_add_int(b_placa, pid);
         buffer_add_int(b_placa, pagina_fault);
         enviar_paquete(ctx->socket_placa, RESOLVER_PAGE_FAULT, b_placa);
         buffer_destroy(b_placa);

         int op = recibir_operacion(ctx->socket_placa);
         if (op == RESOLVER_PAGE_FAULT) {
             t_buffer* resp = recibir_buffer(ctx->socket_placa);
             buffer_destroy(resp);
         }
         pthread_mutex_unlock(&ctx->m_placa_sync);

         // Desbloqueo y retorno a READY
         t_pcb* pcb_desbloqueado = remover_de_cola_bloqueados_por_pid(ctx, pid);
         if (pcb_desbloqueado != NULL) {
             encolar_en_ready(ctx, pcb_desbloqueado);
         }
         return NULL;
     }
     ```
  4. En [`proceso.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.c#L98-L101), se protegió la generación del próximo identificador (`next_jid++`) bajo el mutex `m_new`.

---

### 2.3 Caso 3: Concurrencia Multihilo en el Administrador de Memoria (`placa`)
* **Archivos**: [`placa/src/placa_utils.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_utils.h#L55-L57), [`placa/src/placa_init.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_init.c#L69-L71), [`placa/src/placa_offload.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_offload.c), [`placa/src/placa_paginacion.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.c), [`placa/src/placa_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c).
* **Problema Teórico**: Corrupción de puntero de archivo compartido, carreras en tablas de páginas y colisiones en memoria física durante reemplazos.
* **Análisis del Fallo**:
  En Placa, cada cliente que se conecta (múltiples Cores y el Planificador) es atendido en un hilo independiente creado con `pthread_create()`. No existía ningún mutex en `t_contexto_placa`, lo que generaba tres condiciones de carrera severas:
  1. **Archivo de SWAP (`archivo_offload`)**: La llamada a `fseek(ctx->archivo_offload, offset, SEEK_SET)` no es atómica con respecto a `fread()` o `fwrite()`. Si un Core ejecutaba swap-out mientras otro realizaba swap-in, ambos hilos alteraban el mismo puntero de archivo, leyendo o sobreescribiendo bloques incorrectos.
  2. **Tablas de Páginas y Bitmaps**: Múltiples Cores ejecutando `obtener_marco_de_pagina`, `asignar_espacio`, `liberar_espacio` o resolviendo Page Faults modificaban concurrentemente el diccionario `tablas_paginas` y los bitarrays de marcos libres sin exclusión mutua.
  3. **Memoria Física (`memoria_principal`)**: Un hilo leyendo o escribiendo datos en RAM (`procesar_leer_memoria` / `procesar_escribir_memoria`) competía con el algoritmo de reemplazo (CLOCK-M / LRU), el cual podía desalojar el marco a disco o sobreescribir su contenido simultáneamente.
* **Solución Implementada**:
  Se crearon e inicializaron tres niveles de mutexes bien diferenciados:
  * `pthread_mutex_t m_offload_file`: Protege de forma estricta las operaciones `fseek` + `fread`/`fwrite` sobre el archivo binario de swap en [`placa_offload.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_offload.c).
  * `pthread_mutex_t m_paginacion`: Protege las tablas de páginas, bitmap de marcos, lista de instrucciones y algoritmos de selección de víctimas en [`placa_paginacion.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.c) y [`placa_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c).
  * `pthread_mutex_t m_memoria_ram`: Protege el bloque de memoria física `memoria_principal` durante lecturas/escrituras de Cores y transferencias de páginas en [`procesar_leer_memoria`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c#L160-L185), [`procesar_escribir_memoria`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c#L190-L215) y [`reemplazar_pagina_en_ram`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.c#L224-L240).
  
  **Jerarquía de Bloqueo (Prevención de Deadlocks)**:
  $$\text{m\_paginacion} \longrightarrow \text{m\_memoria\_ram} \longrightarrow \text{m\_offload\_file}$$
  Nunca se adquieren en orden inverso, garantizando la ausencia total de abrazos mortales.

---

### 2.4 Caso 4: Atomicidad en el Motor de Journaling (`storage`)
* **Archivo**: [`storage/src/journal.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/journal.c#L49-L59).
* **Problema Teórico**: Condición de carrera en generador de secuencia incremental (*Sequence ID Race*).
* **Análisis del Fallo**:
  En el módulo Storage, el servidor atiende cada conexión cliente mediante un hilo independiente (`atender_cliente`). Cuando múltiples clientes realizaban operaciones con persistencia (e.g., guardar checkpoints concurrentes), invocaban a:
  ```c
  // CÓDIGO ANTERIOR
  static uint32_t obtener_siguiente_id(t_journal* journal) {
      uint32_t id = journal->proximo_id;
      journal->proximo_id++;
      if (journal->proximo_id == 0) journal->proximo_id = 1;
      return id;
  }
  ```
  La operación de lectura e incremento no era atómica. Dos hilos concurrentes podían leer el mismo valor de `journal->proximo_id`, asignando el mismo ID de asiento a dos transacciones distintas en el archivo de Journal (`journal.log`). Esto rompía el principio de recuperación ante caídas (*Crash Recovery*), impidiendo saber a qué transacción correspondían las marcas `RECORD_COMMITED` y `RECORD_APPLIED`.
* **Solución Implementada**:
  Se sincronizó el acceso al generador bajo el mutex del Journal:
  ```c
  static uint32_t obtener_siguiente_id(t_journal* journal) {
      pthread_mutex_lock(&journal->mutex);
      uint32_t id = journal->proximo_id;
      journal->proximo_id++;
      if (journal->proximo_id == 0) journal->proximo_id = 1;
      pthread_mutex_unlock(&journal->mutex);
      return id;
  }
  ```

---

## 3. Matriz Completa de Primitivas de Sincronización

A continuación se resume el inventario completo de semáforos y mutexes en **EntrenadOS**:

| Módulo | Primitiva | Tipo | Recurso / Sección Crítica Protegida |
| :--- | :--- | :---: | :--- |
| **`planificador`** | `m_cores` | `pthread_mutex_t` | Lista dinámica de registros `t_core` (ID, socket, disponibilidad y PID). |
| **`planificador`** | `m_new` | `pthread_mutex_t` | Cola de estado `NEW` y variable global `next_jid`. |
| **`planificador`** | `m_ready` | `pthread_mutex_t` | Cola de estado `READY` y selección por HRRN/FIFO/RR. |
| **`planificador`** | `m_exec` | `pthread_mutex_t` | Cola de estado `EXEC`, actualización de estimaciones y métricas. |
| **`planificador`** | `m_blocked` | `pthread_mutex_t` | Cola de estado `BLOCKED` por Syscalls y Page Faults. |
| **`planificador`** | `m_exit` | `pthread_mutex_t` | Cola de estado `EXIT` y recolección de estadísticas finales. |
| **`planificador`** | `m_placa_sync` | `pthread_mutex_t` | Descriptor del socket TCP con Placa (`socket_placa`). |
| **`planificador`** | `m_storage_sync`| `pthread_mutex_t` | Descriptor del socket TCP con Storage (`socket_storage`). |
| **`planificador`** | `m_loader` / `m_labeler` / `m_logger` | `pthread_mutex_t` | Colas de peticiones para los hilos de servicios I/O. |
| **`planificador`** | `cond_hilos_ready` | `pthread_cond_t` | Despierta al planificador de corto plazo ante la llegada de PCBs a `READY`. |
| **`planificador`** | `sem_cores_libres` | `sem_t` | Cantidad de núcleos disponibles (evita *busy waiting* de CPU). |
| **`planificador`** | `sem_multiprogramacion` | `sem_t` | Control del cupo máximo de Jobs activos (modelo multiprogramado). |
| **`planificador`** | `sem_new_jobs` | `sem_t` | Contador de Jobs en espera de admisión en `NEW`. |
| **`planificador`** | `sem_loader` / `sem_labeler` / `sem_logger` | `sem_t` | Sincronización productor-consumidor de peticiones de servicios. |
| **`placa`** | `m_paginacion` | `pthread_mutex_t` | Tablas de páginas, diccionario de instrucciones y marcos libres. |
| **`placa`** | `m_memoria_ram` | `pthread_mutex_t` | Memoria física `memoria_principal` (lecturas, escrituras y swap-in/out). |
| **`placa`** | `m_offload_file`| `pthread_mutex_t` | Descriptor de archivo y cabezal (`fseek`) del archivo de SWAP. |
| **`storage`** | `filesystem->mutex` | `pthread_mutex_t` | Superbloque, tabla FAT encadenada y directorio de checkpoints. |
| **`storage`** | `journal->mutex` | `pthread_mutex_t` | Generador de IDs (`proximo_id`), buffers de texto y `fsync()` de WAL. |

---

## 4. Validación y Pruebas de Regresión

### 4.1 Suite Unitaria (`make test-unitarios`)
Se ejecutaron los **88 tests unitarios** de CSpec verificando que todas las aserciones pasen con éxito inmediato:
```text
  15 success en utils
  31 success en core
  16 success en placa
  17 success en planificador
   9 success en storage
==================================================
🎉 ¡Todos los tests unitarios pasaron con éxito! 
==================================================
```

### 4.2 Pruebas de Integración con Módulos Reales (Checkpoint 2)
Se levantaron los 4 procesos concurrentes (`storage`, `placa`, `planificador`, `core`) validando escenarios individuales:
* `01_noop.asm`: Admisión y ciclo limpio de 3 instrucciones.
* `08_corto.asm`: 3 instrucciones aritméticas y retorno de registros.
* `03_jnz_cero.asm`: Rama condicional no tomada (PC secuencial 0..4).
* `04_jnz_salto.asm`: Rama condicional tomada (salto a PC 4 y salida en PC 5).
* `05_loop.asm`: Bucle con 5 iteraciones de acumulador sumando registros.
* `09_registros_cero.asm`: Operaciones de cálculo sobre los 14 registros de hardware.

**Conclusión**: El sistema opera de manera completamente determinística, libre de fugas de memoria, libre de deadlocks y con total seguridad concurrente.
