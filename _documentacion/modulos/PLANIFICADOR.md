# Documentación del Módulo: `planificador`

El módulo `planificador` es el **Kernel del Sistema Operativo** en **EntrenadOS**. Administra el ciclo de vida de los procesos (**Jobs**), sus estados de transición, las colas de planificación de largo y corto plazo (**FIFO**, **Round Robin** y **HRRN**), la sincronización con semáforos del grado de multiprogramación, la asignación a múltiples núcleos de CPU (**Cores**), el control del temporizador de Quantum y la delegación de llamadas al sistema (**Syscalls** de Servicios y Checkpoints a **Storage**).

---

## 1. Fundamentos Teóricos de Sistemas Operativos

### 1.1 Modelo de 5 Estados del Proceso
Cada Job en el sistema transita por el modelo clásico de 5 estados:
```
           ┌──────────┐
           │   NEW    │
           └────┬─────┘
                │ Admisor (Grado Multiprogramación)
                ▼
      ┌──> ┌──────────┐ ── Dispatcher (FIFO/RR/HRRN) ──> ┌──────────┐
      │    │  READY   │                                   │   EXEC   │
      │    └──────────┘ <── Fin de Quantum (Desalojo) ─── └────┬─────┘
      │         ▲                                              │
      │         │ I/O / Page Fault Resuelto                    │ Bloqueo (Syscall / PF)
      │    ┌────┴─────┐                                        ▼
      └─── │ BLOCKED  │ <──────────────────────────────────────┘
           └──────────┘
                │ EXIT
                ▼
           ┌──────────┐
           │   EXIT   │
           └──────────┘
```
1. **NEW**: El Job ha sido creado con su estructura **PCB** inicializada, en espera de cupo de multiprogramación.
2. **READY**: El proceso reside en memoria y compite por ser asignado a un Core libre.
3. **EXEC**: El proceso posee asignado un Core y ejecuta instrucciones de su ciclo de instrucción.
4. **BLOCKED**: El proceso fue desalojado voluntariamente (por una Syscall que requiere I/O o servicios) o involuntariamente (por un **Page Fault** en memoria).
5. **EXIT**: El proceso culminó su ejecución (instrucción `EXIT` o error irrecuperable), liberando recursos y emitiendo estadísticas finales.

### 1.2 Algoritmos de Planificación de Corto Plazo

#### A. First-In, First-Out (FIFO)
Algoritmo no apropiativo. Los procesos se atienden en estricto orden cronológico de llegada a la cola de `READY`.

#### B. Round Robin (RR)
Algoritmo apropiativo. Cada proceso ejecuta en el Core asignado como máximo durante un intervalo de tiempo denominado **Quantum** ($q$).
- Si el proceso no termina antes de que expire el quantum, un hilo temporizador (`hilo_timer_quantum`) emite una interrupción `FIN_QUANTUM` al Core.
- El Core desaloja el Job, devuelve su contexto actualizado y el Planificador lo reubica al final de la cola de `READY`.

#### C. Highest Response Ratio Next (HRRN)
Algoritmo no apropiativo que corrige la inanición (*starvation*) típica de algoritmos como SJF (Shortest Job First) mediante el cálculo del **Ratio de Respuesta ($R$)**:
$$R = 1 + \frac{W}{S}$$
Donde:
- $W$: Tiempo de espera acumulado en la cola de `READY` (en milisegundos).
- $S$: Próxima estimación de ráfaga de CPU.

El Planificador calcula el ratio de todos los procesos en `READY` y selecciona aquel con el **mayor valor de $R$**.
La estimación de ráfaga se actualiza mediante alisado exponencial con factor $\alpha$:
$$S_{n+1} = \alpha \cdot R_n + (1 - \alpha) \cdot S_n$$
Donde $R_n$ es la ráfaga real ejecutada en la última asignación de CPU.

---

## 2. Estructuras de Datos y Modelo Conceptual

### 2.1 Bloque de Control de Proceso (`t_pcb`)
Ubicación: [`planificador/src/proceso.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.h#L40-L65)

Representa al proceso ante el Sistema Operativo:
```c
typedef struct {
    int pid;                              // Identificador único del Job
    t_estado estado;                      // NEW, READY, EXEC, BLOCKED, EXIT
    int quantum;                          // Quantum restante (para RR)
    t_contexto_ejecucion registros;       // Registros de CPU (PC, AX..DX, P0..P5, E1..E3)
    
    // Métricas y Planificación
    double estimacion_proxima_rafaga;     // Valor S_n para HRRN
    int64_t tiempo_llegada_ready;         // Timestamp del momento en que ingresó a READY
    t_registroDeTiempo metricas_tiempo;   // Tiempos acumulados en NEW, READY, EXEC, BLOCKED
    t_cantidadesDeInteres contadores;     // Conteo de Syscalls, Page Faults y ráfagas
} t_pcb;
```

### 2.2 Contexto Global del Planificador (`t_contexto_planificador`)
Ubicación: [`planificador/src/estructuras_planificador.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/estructuras_planificador.h#L20-L55)

```c
typedef struct t_contexto_planificador {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    int socket_placa;
    int socket_storage;

    // Control dinámico de Cores
    t_list* cores;                        // Registros de los Cores conectados, identificados por ID
    pthread_mutex_t m_cores;              // Protege la lista y el estado de cada Core

    // Parámetros de Planificación
    char* algoritmo_planificacion;        // "FIFO", "RR", "HRRN"
    int quantum;                          // Valor del quantum en milisegundos
    double hrrn_alfa;                     // Coeficiente alfa (0.0 a 1.0)
    double estimacion_inicial;            // Ráfaga inicial estimada
    int grado_multiprogramacion;          // Límite de procesos activos simultáneos

    // Colas de Estados Protegidas por Mutex
    t_list* cola_new;
    t_list* cola_ready;
    t_list* cola_exec;
    t_list* cola_blocked;
    t_list* cola_exit;

    pthread_mutex_t m_new, m_ready, m_exec, m_blocked, m_exit;
    sem_t sem_grado_multiprogramacion;    // Control de admisión a memoria
    sem_t sem_procesos_ready;             // Despertador del planificador de corto plazo
} t_contexto_planificador;
```

Cada registro `t_core` contiene el ID, socket, disponibilidad y PID en ejecución. La lista crece al conectarse nuevos Cores y se actualiza al desconectarse; los IDs no se usan como índices ni existe un límite fijo de diez.

```c
typedef struct {
    int id;
    int socket;
    bool libre;
    int pid;
} t_core;
```

---

## 3. Análisis Archivo por Archivo

### 3.1 [`main.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/main.c)
* **Qué hace**: Punto de arranque del módulo Planificador.
* **Cómo lo hace**:
  1. Carga la configuración con `planificador_cargar_configuracion()`.
  2. Lanza los hilos planificadores concurrentes mediante `iniciar_hilos_planificadores()`.
  3. Si se proporciona un script inicial por argumento (`argv[2]`), ingresa el proceso 0 al sistema con `ingresar_proceso_al_sistema()`.
  4. Inicia el servidor multihilo con `iniciar_servidor_planificador()`.

---

### 3.2 [`planificador_init.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_init.h) y [`planificador_init.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_init.c)
* **Qué hace**: Carga archivos de configuración e inicializa todas las listas y primitivas de sincronización.
* **Cómo lo hace**:
  - `validar_y_cargar_configuracion`: Lee `PUERTO_ESCUCHA`, `IP_PLACA`, `PUERTO_PLACA`, `IP_STORAGE`, `PUERTO_STORAGE`, `ALGORITMO_PLANIFICACION`, `QUANTUM`, `HRRN_ALFA`, `ESTIMACION_INICIAL`, `GRADO_MULTIPROGRAMACION`.
  - Inicializa las 5 listas de estados (`list_create()`).
  - Inicializa los mutexes: `pthread_mutex_init(&ctx->m_new, NULL)`, etc.
  - Inicializa el semáforo contador de grado de multiprogramación: `sem_init(&ctx->sem_grado_multiprogramacion, 0, ctx->grado_multiprogramacion)`.
  - Inicializa `sem_init(&ctx->sem_procesos_ready, 0, 0)`.

---

### 3.3 [`proceso.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.h) y [`proceso.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.c)
* **Qué hace**: Gestión del ciclo de vida del PCB, manipulación de colas y liberación total de memoria.
* **Cómo lo hace**:
  - `crear_pcb(int pid)`: Aloca un `t_pcb`, pone el `estado = ESTADO_NEW`, inicializa el contador de quantum, pone los 14 registros de CPU en 0 e inicia los temporizadores con `temporal_create()`.
  - `destruir_pcb(t_pcb* pcb)`: Destructor profundo que destruye los 5 temporizadores `t_temporal*` en `pcb->times`, libera `pcb->info_plani`, `pcb->cantidadesDeDatos` y la estructura del PCB, asegurando 0 fugas de memoria con Valgrind.
  - `ingresar_proceso_al_sistema(t_contexto_planificador* ctx, char* path)`: Genera atómicamente el siguiente JID (`next_jid++` bajo `m_new`), notifica la creación a Placa bajo `m_placa_sync` y encola en `cola_new` señalizando `sem_new_jobs`.
  - `buscar_pcb_en_cola(t_list* cola, int pid)`: Recorre linealmente la lista protegida y retorna el puntero al PCB que coincida con el PID.
  - `remover_de_cola_por_pid(t_list* cola, int pid)`: Busca el PCB, lo remueve de la lista sin destruirlo y lo retorna para permitir su transición hacia otra cola.
  - `obtener_core_libre(t_contexto_planificador* ctx)`: Busca en la lista dinámica bajo el mutex `m_cores` y reserva el primer Core libre, retornando su ID (o `-1` si no hay ninguno disponible).

---

### 3.4 [`planificador_sched.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_sched.h) y [`planificador_sched.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_sched.c)
* **Qué hace**: Hilos planificadores de largo y corto plazo, cálculo de HRRN y dispatch a Cores libre de deadlocks.
* **Cómo lo hace**:
  1. `hilo_largo_plazo`:
     - Espera en `sem_wait(&ctx->sem_new_jobs)` y `sem_wait(&ctx->sem_multiprogramacion)`.
     - Extrae el primer PCB de `cola_new` bajo el mutex `m_new`.
     - Transiciona el PCB a `READY`, emite el log obligatorio y despierta al corto plazo con `cond_hilos_ready`.
  2. `hilo_corto_plazo`:
     - Bucle que espera cuando `cola_ready` está vacía mediante `pthread_cond_wait(&ctx->cond_hilos_ready, &ctx->m_ready)`.
     - Espera a que exista al menos un Core libre con `sem_wait(&ctx->sem_cores_libres)`.
     - Manejo estricto de errores: si `obtener_core_libre` falla o `pcb == NULL`, se desbloquea `m_ready` y se devuelve el token al semáforo con `sem_post(&ctx->sem_cores_libres)` para evitar auto-deadlocks.
     - **Selección de PCB**:
       - Si el algoritmo es **FIFO** o **RR**: Selecciona el primer elemento de `cola_ready`.
       - Si es **HRRN**: Recorre la lista de `cola_ready`, calcula para cada proceso $R = 1 + \frac{\text{tiempo\_espera}}{\text{estimacion}}$ y extrae el que tenga el mayor ratio.
     - Remueve el PCB de `cola_ready`, lo agrega a `cola_exec` y marca el Core como ocupado.
     - Envía el paquete `EJECUTAR_PROCESO` al socket del Core con el JID y el contexto de ejecución.
     - Si el algoritmo es `RR`, lanza un hilo temporizador `hilo_timer_quantum` con el tiempo del quantum.

---

### 3.5 [`planificador_handlers.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_handlers.h) y [`planificador_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_handlers.c)
* **Qué hace**: Atiende las señales y devoluciones de contexto emitidas por los Cores con exclusión mutua en red.
* **Cómo lo hace**:
  - `manejar_fin_quantum`: Recibe el contexto actualizado del Job. Remueve el PCB de `cola_exec`, marca el Core como libre, actualiza la ráfaga real ejecutada, reencola el proceso al final de `cola_ready` y notifica con `sem_post(&ctx->sem_cores_libres)`.
  - `manejar_fin_proceso`: Pasa el PCB a `cola_exit`, libera el Core, notifica a Placa bajo `m_placa_sync` con `FINALIZAR_JOB` para desasignar marcos y estructuras de swap, imprime las métricas obligatorias del proceso y libera cupo de multiprogramación con `sem_post(&ctx->sem_multiprogramacion)`.
  - `manejar_page_fault`: Pasa el PCB a `cola_blocked` y libera inmediatamente el Core (`sem_post(&ctx->sem_cores_libres)`). Lanza en paralelo un hilo [`hilo_resolver_page_fault`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_handlers.c#L140-L177) que emite `RESOLVER_PAGE_FAULT` y aguarda la confirmación de Placa bajo `m_placa_sync`, devolviendo luego el PCB a `cola_ready` sin interferir con las peticiones de otros hilos.
  - `manejar_syscalls_bloqueantes`: Despacha pedidos a los hilos de servicios o al subsistema de Storage según el código de operación recibido.

---

### 3.6 [`planificador_syscalls.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_syscalls.h) y [`planificador_syscalls.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_syscalls.c)
* **Qué hace**: Hilo temporizador de Quantum y atención asíncrona de servicios I/O.
* **Cómo lo hace**:
  - `hilo_timer_quantum`: Duerme durante `ctx->quantum * 1000` microsegundos. Al despertar, verifica bajo mutex si el proceso sigue ejecutando en ese core. En caso afirmativo, envía el código `FIN_QUANTUM` por el socket del Core para forzar la interrupción.
  - Hilos de Servicios (`hilo_servicio_loader`, `hilo_servicio_labeler`, `hilo_servicio_logger`): Simulan la atención de servicios externos y devuelven el PCB a `READY` al completar la tarea.
  - `hilo_manejo_checkpoint`: Delega las operaciones `GUARDAR_CHECKPOINT`, `CARGAR_CHECKPOINT` y `ELIMINAR_CHECKPOINT` al módulo Storage mediante sockets.

---

### 3.7 Servidor y conexiones de CORE
Archivos: [`planificador_server.c`](../../planificador/src/planificador_server.c), [`planificador_core.c`](../../planificador/src/planificador_core.c) y sus encabezados.
* **`planificador_server.c`**: Abre el socket servidor, acepta conexiones y crea un worker por conexión. También conserva las conexiones salientes con Placa y Storage.
* **`planificador_core.c`**: Atiende cada conexión de CORE: valida el handshake y que el identificador no sea negativo, registra o elimina su registro de la lista dinámica y despacha los mensajes recibidos a los handlers del Planificador.
* **Cómo lo hace**:
  - El worker de CORE atiende eventos como fin de quantum, fin de proceso, page fault y syscalls.
  - La lógica de transición y atención de esos eventos permanece en `planificador_handlers.c`; el componente CORE se ocupa de la conexión y el despacho.

---

## 4. Requisitos y Logs Obligatorios de la Consigna

En el documento de consigna (`TP 2C2026 - EntrenadOS.pdf`, pág. 14):
* **Cambio de Estado**:
  `"## (<PID>) <ESTADO_ANTERIOR> -> <ESTADO_ACTUAL>"`
* **Fin de Proceso y Métricas**:
  Emisión del resumen de tiempos acumulados en cada estado, cantidad total de ráfagas ejecutadas, cantidad de Page Faults ocurridos y llamadas al sistema atendidas.
* **Desalojo por Fin de Quantum**:
  `"## (<PID>) Desalojado por fin de Quantum"`

---

## 5. Configuración y Tests Unitarios

* **Archivo de Configuración (`planificador.config`)**:
  - `PUERTO_ESCUCHA`: Puerto local de escucha del Planificador.
  - `IP_PLACA`, `PUERTO_PLACA`: Conexión con el módulo Memoria.
  - `IP_STORAGE`, `PUERTO_STORAGE`: Conexión con el módulo Storage.
  - `ALGORITMO_PLANIFICACION`: `FIFO`, `RR` o `HRRN`.
  - `QUANTUM`: Tiempo de quantum en ms para Round Robin.
  - `HRRN_ALFA`: Factor de ponderación alfa para la fórmula exponencial de HRRN.
  - `ESTIMACION_INICIAL`: Ráfaga inicial en ms asignada a los nuevos procesos.
  - `GRADO_MULTIPROGRAMACION`: Cantidad máxima de procesos activos en memoria.
* **Tests Unitarios en [`planificador/tests/`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests)**:
  - 7 archivos de prueba correspondientes a los 7 `.c` del módulo.
  - 17 casos de prueba unitaria ejecutables con `make -C planificador test` (17/17 éxitos).
