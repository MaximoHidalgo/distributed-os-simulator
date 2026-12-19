# Guía Completa de Estudio para el Coloquio Oral — EntrenadOS (Sistemas Operativos)

> **Propósito de esta guía:** Prepararte para defender el trabajo práctico **EntrenadOS** relacionando **cada concepto teórico de la cátedra** (`Resumen SO.pdf`) con **la lógica real implementada en el TP** (`TP 2C2026 - EntrenadOS.pdf` y nuestro repositorio), sin memorizar código línea por línea, sino dominando el *qué hace cada módulo*, *cómo se comunica con los demás*, *por qué se tomaron esas decisiones de diseño* y *qué problemas reales aparecieron y cómo se resolvieron*.

---

## 1. Qué evalúan en el coloquio (y cómo estructurar tus respuestas)

Según la consigna oficial (`TP 2C2026 - EntrenadOS.pdf`, págs. 5–6):
- La defensa es **individual y no recuperable**.
- Se evalúa la **relación entre la teoría vista en la materia y lo implementado** en el TP. Una implementación o explicación que contradiga la teoría es causal de desaprobación.
- Cuando algo quedó a criterio del grupo (protocolos, estructuras administrativas, sincronización, formato del Journal), el docente espera que **justifiques el diseño y sus trade-offs** (ventajas vs. desventajas frente a alternativas).

### Regla de oro para responder cualquier pregunta en el oral
Usá siempre la estructura de 4 pasos:
1. **Definición teórica breve** (1–2 oraciones usando la terminología de la cátedra).
2. **Cómo se traduce en EntrenadOS** (qué módulo lo resuelve, qué estructuras lógicas usa y cómo interactúa con los otros módulos).
3. **Diferencia o simplificación respecto a un SO real** (esto demuestra comprensión profunda).
4. **Un problema real o caso borde que contemplamos** (muestra que realmente trabajaste y debugueaste el sistema).

---

## 2. Mapa Maestro: Teoría de SO ↔ Aplicación en EntrenadOS

Esta tabla cruza las **14 unidades del apunte teórico** (`Resumen SO.pdf`) con nuestro TP para que puedas ubicar rápidamente cualquier pregunta.

| Unidad Teórica (`Resumen SO.pdf`) | Concepto Clave | Cómo se aplica en EntrenadOS | Simplificación respecto de un SO real |
| :--- | :--- | :--- | :--- |
| **1. Arquitectura** | Registros, ciclo de instrucción (`Fetch-Decode-Execute-Interrupt`), interrupciones, excepciones | El **Core** ejecuta `Fetch` (pide instrucción a Placa), `Decode`, `Execute` y `Check Interrupt` (chequea `FIN_QUANTUM`). El `Page Fault` actúa como una **excepción de tipo fallo** (corregible y reanudable). | No hay código máquina binario ni bus físico; las instrucciones son strings en pseudocódigo y la comunicación ocurre por sockets TCP. |
| **2. Sistemas Operativos** | Modo Usuario vs. Modo Kernel, Syscalls vs. Wrappers | El **Core** simula la ejecución en modo usuario y delega al **Planificador** (rol de Kernel) todas las operaciones privilegiadas (`INIT_JOB`, `ALLOC`, `FREE`, servicios de E/S, checkpoints, `EXIT`). | En un SO real hay una única instrucción de trap (`syscall`/`int 0x80`) con número de servicio en registro; aquí cada syscall tiene su propio nombre en el script para claridad. |
| **3. Procesos** | Programa (estático) vs. Proceso (dinámico), PCB, modelo de 5 estados, Context Switch | Un archivo `.asm` es el programa; un **Job** (con su `JID` y su `t_pcb` en Planificador) es el proceso. Gestiona **5 estados**: `NEW`, `READY`, `EXEC`, `BLOCKED`, `EXIT`. El *context switch* ocurre enviando/recibiendo los 14 registros entre Planificador y Core. | No existe estado `SUSPENDED` (no hay planificador de mediano plazo a nivel proceso completo; el swapping se maneja por demanda a nivel de páginas en Placa). |
| **4. Planificación** | Largo plazo (multiprogramación) y Corto plazo (`FIFO`, `RR`, `HRRN`), *aging*, métricas | `hilo_largo_plazo` pasa `NEW → READY` en FIFO acotado por `sem_multiprogramacion`. `hilo_corto_plazo` despacha `READY → EXEC` con `FIFO`, `RR` (con desalojo por quantum) o `HRRN` (sin desalojo, con estimación exponencial y *aging* implícito). | En EntrenadOS el grado de multiprogramación limita Jobs simultáneos residentes sin exigir reserva previa de RAM en `NEW → READY` porque la memoria es bajo demanda y el Job nace con 0 páginas. |
| **5. Hilos** | Hilos de Usuario (ULT) vs. Hilos de Kernel (KLT), TCB, pila propia vs. heap compartido | Todos los módulos corren sobre Linux usando `pthreads`, que son **KLTs** (1:1 con el kernel Linux). Así, el Planificador atiende múltiples Cores, servicios y planificadores en verdadero paralelismo y una E/S bloqueante en un hilo (como `Labeler` esperando teclado) **no frena a los demás hilos**. | Los Jobs simulados son monohilo (cada Job tiene un solo `PC` y un único flujo); el multihilo real vive dentro de los procesos servidores del TP. |
| **6. Arquitectura de Kernel** | Monolítico vs. Capas vs. Microkernel | EntrenadOS refleja una filosofía cercana a un **Microkernel / servicios desacoplados**: Planificador, Core, Placa y Storage son procesos independientes que se comunican por paso de mensajes (sockets TCP), con aislamiento de fallos y despliegue distribuido. | En un microkernel real el IPC ocurre dentro de una misma máquina (con overhead de cambios de contexto/modo); aquí el IPC es sobre red (sockets TCP), sumando latencia de red y serialización. |
| **7. Concurrencia y Sincronización** | Sección crítica, *race condition*, exclusión mutua, semáforos, Productor-Consumidor, variables de condición | Eliminamos toda espera activa (*busy waiting*) combinando `pthread_mutex_t` (exclusión mutua en colas, tablas, sockets), `sem_t` (productor-consumidor en `NEW`, `Cores libres`, `Loader`/`Labeler`/`Logger`, `multiprogramación`) y `pthread_cond_t` (`READY` no vacía y cierre de hilos). | No usamos soluciones de software tipo Dekker/Peterson ni spinlocks puros porque desperdician CPU; delegamos el bloqueo pasivo al kernel vía POSIX (`futex`). |
| **8. Deadlock** | 4 condiciones de Coffman, prevención (orden total de recursos), detección | Prevenimos deadlocks rompiendo la **espera circular** mediante jerarquía fija de locks (ej. en Placa siempre `m_paginacion → m_memoria_ram`) y no reteniendo locks de colas al hacer operaciones de red o disco. | No implementamos Algoritmo del Banquero ni detección periódica de ciclos sobre Jobs, porque los Jobs no compiten por múltiples recursos heterogéneos bloqueados en cadena (solo lockean marcos de una instrucción o syscall a la vez). |
| **9. Memoria Real y MMU** | Address binding dinámico, direcciones lógicas vs. físicas, fragmentación interna vs. externa | El address binding es **en tiempo de ejecución** mediante la **MMU** del Core. Cada `ALLOC` arranca al inicio de página; la paginación **elimina la fragmentación externa** a costa de **fragmentación interna** en la última página asignada. | No hay hardware MMU ni registros base/límite ni TLB en el Core; la MMU consulta a Placa vía red en cada traducción. |
| **10–11. Memoria Virtual** | Paginación bajo demanda, tabla de páginas, bits P/U/M/Lock, Page Fault, reemplazo global (`LRU`, `CLOCK-M`), Offload/Swap, *Thrashing* | En **Placa**: asignación dinámica, carga bajo demanda (0 marcos al nacer), reemplazo de **alcance global** con `LRU` o `CLOCK-M`, respaldo en archivo **Offload** (solo baja a disco si `M=1`) y **page locking** durante E/S. | Las tablas de páginas son de un solo nivel (en RAM administrativa de Placa, fuera de la memoria de usuario), no jerárquicas ni hasheadas; además mantuvimos un vector invertido `paginas_en_ram[]` por marco para que el reemplazo global sea $O(\text{marcos})$. |
| **12–13. Filesystem y FAT** | Bloques lógicos, Superbloque, asignación encadenada (FAT32), directorio plano, persistencia | En **Storage**: volumen `storage.dat` con **Superbloque** (bloque 0, firma `FAT32_TRAIN`), **Tabla FAT** (punteros de 28 bits efectivos sobre `uint32_t`, `0x0` libre, `0x0FFFFFFE` reservado, `0x0FFFFFFF` EOF), **Directorio raíz** fijo y **Bloques de datos**. | Directorio único plano (sin subdirectorios), sin permisos UNIX ni timestamps complejos, y una sola tabla FAT (la tolerancia a fallos la provee el Journal en lugar de FAT2). |
| **13 bis. Journaling (WAL)** | Integridad ante caídas, *Write-Ahead Logging*, atomicidad, durabilidad, idempotencia | Cada `SAVE` o `RM` escribe primero un asiento completo en `journal.log` con `fwrite + fflush + fsync` hasta `RECORD_COMMITED`, recién después modifica `storage.dat` y cierra con `RECORD_APPLIED`. Al reiniciar: sin `COMMIT` se descarta; con `COMMIT` sin `APPLIED` se re-aplica. | Se persiste como archivo de texto legible con operaciones completas (`OP_DIR`, `OP_FAT`, `OP_WRITE` en hex) en lugar de un journal binario circular en bloques del volumen. |
| **14. Entrada / Salida** | E/S bloqueante vs. no bloqueante, síncrona vs. asíncrona, buffering, colas por dispositivo, DMA | `Loader`, `Labeler`, `Logger` y `Storage` actúan como dispositivos de E/S **bloqueantes**: el Job pasa a `BLOCKED` y libera el Core. El **page locking** modela exactamente el *I/O interlock* necesario en **DMA** para que el dispositivo transfiera sobre direcciones físicas sin que el reemplazo le saque el marco. | Los dispositivos no generan interrupciones físicas por hardware: el hilo del servicio en Planificador notifica la finalización reencolando el PCB a `READY`. |

---

## 3. Arquitectura Distribuida, Conexiones y Protocolo de Comunicación

### 3.1 Topología Cliente-Servidor y Orden de Arranque

EntrenadOS está compuesto por **4 procesos reales independientes en Linux** (más la librería compartida `utils`):

```
                    ┌───────────────────────────┐
                    │          STORAGE          │
                    │  Servidor TCP (:8082)     │
                    │  FAT32_TRAIN + Journal    │
                    └─────────────▲─────────────┘
                                  │ (1 conexión persistente,
                                  │  protegida por m_storage_sync)
┌──────────────────┐              │              ┌───────────────────────────┐
│      CORE 1..N   ├──────────────┼─────────────►│           PLACA           │
│  Cliente TCP     │  Fetch, MMU, │              │  Servidor TCP (:8081)     │
│  Ciclo + MMU     │  Read/Write, │              │  RAM + Tablas + Offload   │
│                  │  Deslockeo   │              └─────────────▲─────────────┘
└────────┬─────────┘              │                            │
         │                        │                            │ (1 conexión persistente,
         │ (1 conexión por Core,  │                            │  protegida por m_placa_sync)
         │  atendida por hilo     │                            │
         │  dedicado atender_core)│                            │
         ▼                        │                            │
┌─────────────────────────────────┴────────────────────────────┴─────────────┐
│                                PLANIFICADOR                                │
│  Servidor TCP (:8080) para N Cores | Cliente TCP de Placa y Storage        │
│  Largo Plazo + Corto Plazo + Servicios (Loader, Labeler, Logger)           │
└────────────────────────────────────────────────────────────────────────────┘
```

**¿Por qué importa el orden de arranque?**
Porque las flechas representan dependencias de conexión:
1. Primero **Storage** y **Placa** (son servidores puros, no se conectan a nadie).
2. Luego **Planificador** (al arrancar se conecta como cliente a Placa y Storage; recién después abre su servidor para Cores y crea el Job inicial `JID 0`).
3. Por último **Core 1..N** (cada Core se conecta como cliente tanto al Planificador como a la Placa; pueden conectarse y desconectarse dinámicamente durante toda la ejecución).

### 3.2 Protocolo de Comunicación sobre Sockets TCP (`utils`)

- **Por qué TCP (`SOCK_STREAM`) y no UDP:** necesitamos entrega ordenada, confiable y sin duplicados de paquetes de control (contextos de CPU, datos de memoria, checkpoints).
- **Framing de mensajes:** como TCP es un flujo continuo de bytes (no preserva fronteras de mensajes), implementamos un protocolo de paquetes auto-delimitados:
  - **Paquete simple (solo código):** `[ int op_code ]`
  - **Paquete con payload:** `[ int op_code | int size | byte[size] stream ]`
  - Toda recepción usa `MSG_WAITALL` para garantizar que no queden lecturas parciales por fragmentación de red, y las funciones de recepción verifican desconexiones (`recv <= 0`) para abortar limpiamente sin desincronizar el protocolo.
- **Handshake inicial obligatorio:** apenas se acepta una conexión TCP, el cliente envía `[HANDSHAKE | modulo_id | id_opcional]` (`CORE` + su `core_id`, o `PLANIFICADOR` + `0`). El servidor valida que el módulo sea esperado (y en el caso de Core, que `core_id >= 0` y no esté duplicado) y responde `HANDSHAKE_EXITOSO` o `HANDSHAKE_FALLIDO`.
- **Serialización en sockets compartidos:**
  - Planificador tiene **un solo socket hacia Placa** y **un solo socket hacia Storage**, pero múltiples hilos (largo plazo, `atender_core`, `Loader`, `Labeler`, `Logger`, `hilo_resolver_page_fault`, `hilo_manejo_checkpoint`) necesitan hablar por ellos.
  - Para evitar que se entremezclen bytes o respuestas de dos pedidos concurrentes, cada par petición-respuesta sobre el socket de Placa está protegido por `m_placa_sync` y sobre el de Storage por `m_storage_sync`.
  - Del mismo modo, en el socket hacia cada Core escriben tanto el hilo de atención de syscalls síncronas (`ALLOC`/`FREE`/`INIT_JOB`) como el hilo de despacho y el timer de quantum (`FIN_QUANTUM`); todas las escrituras hacia un Core se serializan bajo `m_cores`.

### 3.3 Resumen: Qué envía y qué recibe cada par de módulos

| Canal | Emisor → Receptor | Mensajes enviados (Qué manda) | Respuesta esperada (Qué recibe) |
| :--- | :--- | :--- | :--- |
| **Core ↔ Placa** | Core → Placa | `PEDIR_TAM_PAGINA` (al iniciar) | `PEDIR_TAM_PAGINA` + `tam_pagina` |
| | Core → Placa | `LEER_INSTRUCCION` (`jid`, `pc`) | `LEER_INSTRUCCION` + string de instrucción |
| | Core → Placa | `PEDIR_MARCO` (`jid`, `nro_pagina`) | `PEDIR_MARCO` + `marco` (o `-1` si Page Fault; si está presente, Placa **lockea** la página) |
| | Core → Placa | `LEER_MEMORIA` (`jid`, lista de `[df, tam]`) | `LEER_MEMORIA` + `total_leido` + bytes |
| | Core → Placa | `ESCRIBIR_MEMORIA` (`jid`, lista de `[df, tam, bytes]`) | `ESCRIBIR_MEMORIA` + confirmación (`1`) |
| | Core → Placa | `DESLOCKEO_PAGINAS` (`jid`) | *(sin respuesta; fire-and-forget ordenado en TCP)* |
| **Planificador ↔ Core** | Planificador → Core | `EJECUTAR_PROCESO` (`jid`, 14 registros) | — *(inicia ciclo de instrucción)* |
| | Planificador → Core | `FIN_QUANTUM` (código solo, desde timer RR) | — *(Core desaloja al chequear interrupciones)* |
| | Core → Planificador | `SYSCALL_INIT_JOB` (`jid`, `archivo`) | `OPERACION_SYSCALL_INIT_JOB_EXITOSO` |
| | Core → Planificador | `SYSCALL_ALLOC` (`jid`, `tamanio`) | `OPERACION_SYSCALL_ALLOC_EXITOSO` + `dir_logica`, o `FALLIDO` / `ERROR_PROTOCOLO` |
| | Core → Planificador | `SYSCALL_FREE` (`jid`, `dir_logica`) | `OPERACION_SYSCALL_FREE_EXITOSO` |
| | Core → Planificador | `FIN_PROCESO`, `FIN_QUANTUM`, `PAGE_FAULT` (`jid`, contexto, y `nro_pagina` en PF) | — *(Core queda libre esperando próximo dispatch)* |
| | Core → Planificador | `SYSCALL_LOAD_BATCH`, `LABEL`, `REPORT`, `SAVE_CHECKPOINT`, `LOAD_CHECKPOINT`, `DELETE_CHECKPOINT` (`jid`, contexto, `param`, lista de `[df, tam]`) | — *(Core queda libre; Job pasa a `BLOCKED`)* |
| **Planificador ↔ Placa** | Planificador → Placa | `CREAR_JOB` (`jid`, `path_asm`) | `CREAR_JOB` (ACK síncrono al terminar de cargar `.asm` y crear tabla de páginas) |
| | Planificador → Placa | `ASIGNAR_ESPACIO` (`jid`, `tamanio`) | `OPERACION_ASIGNAR_ESPACIO_EXITOSO` + `DIRECCION_ASIGNADA(dir_logica)` o `FALLIDO` |
| | Planificador → Placa | `LIBERAR_ESPACIO` (`jid`, `dir_logica`) | `OPERACION_LIBERAR_ESPACIO_EXITOSO` |
| | Planificador → Placa | `RESOLVER_PAGE_FAULT` (`jid`, `nro_pagina`) | `RESOLVER_PAGE_FAULT` + `jid` |
| | Planificador → Placa | `LEER_MEMORIA` / `ESCRIBIR_MEMORIA` (en servicios y checkpoints) | Bytes leídos / confirmación de escritura |
| | Planificador → Placa | `DESLOCKEO_PAGINAS` (`jid`) / `FINALIZAR_JOB` (`jid`) | *(sin respuesta)* |
| **Planificador ↔ Storage** | Planificador → Storage | `GUARDAR_CHECKPOINT` (`nombre`, `tam`, `bytes`) | `CHECKPOINT_OK` o `CHECKPOINT_ERROR` + motivo legible |
| | Planificador → Storage | `CARGAR_CHECKPOINT` (`nombre`) | `CHECKPOINT_OK` + `tam` + `bytes`, o `CHECKPOINT_ERROR` + motivo |
| | Planificador → Storage | `ELIMINAR_CHECKPOINT` (`nombre`) | `CHECKPOINT_OK` o `CHECKPOINT_ERROR` + motivo |

---

## 4. Diseño Interno Módulo por Módulo (Lógica, Estructuras y Trade-offs)

### 4.1 Módulo: Planificador (El Kernel del Cluster)

#### Qué responsabilidad cumple
Administra el ciclo de vida completo de los Jobs (modelo de **5 estados**), controla el grado de multiprogramación, decide qué Job ejecuta en qué Core, atiende las syscalls, coordina los 3 servicios bloqueantes (`Loader`, `Labeler`, `Logger`) e interactúa con Placa y Storage.

#### Estructura del PCB (`t_pcb`)
Cada Job tiene un PCB en memoria del Planificador con:
- **Identificación y estado:** `pid` (`JID`), `estado` (`NEW`, `READY`, `EXEC`, `BLOCKED`, `EXIT`), `motivo_fin` (por defecto `"EXIT"`, o `"OUT_OF_MEMORY"`, `"STORAGE_SIN_ESPACIO_FAT"`, `"STORAGE_DIRECTORIO_LLENO"`, `"CHECKPOINT_INEXISTENTE"`, etc.).
- **Contexto de ejecución:** los 14 registros `uint32_t` del Core (`PC`, `P0..P5`, `AX..DX`, `E1..E3`), inicializados en `0`.
- **Datos de planificación (HRRN):** `estimacion_proxima_rafaga` inicializada con `ESTIMACION_INICIAL`.
- **Métricas y temporizadores:**
  - `tiempo_estado_actual` (reloj total desde la creación hasta `EXIT`).
  - `tiempo_en_new` / `acumulado_espera_new`.
  - `tiempo_espera_en_ready` / `acumulado_espera_ready`.
  - `tiempo_en_ejecucion` (mide la última ráfaga real de CPU para actualizar HRRN).
  - Contadores: `cantLlamadasAlSistema`, `cantPagFault`, `cantTransicionesReadyToExec`.
  - **Memoria dinámica real:** `tamanioActualMemDinamica`, `tamanioMaxMemDinamica` (el pico) y un diccionario `asignaciones_activas` (`dir_logica → tamaño`) para restar exactamente lo liberado en cada `FREE` y no sobreestimar el pico.

#### Planificación de Largo Plazo (`hilo_largo_plazo`)
- **Lógica:** Espera pasivamente con dos semáforos: primero `sem_new_jobs` (que haya al menos un Job en `NEW`) y luego `sem_multiprogramacion` (inicializado en `GRADO_MULTIPROGRAMACION`). Cuando ambos están disponibles, saca el primer Job de `cola_new` (**FIFO**) y lo pasa a `READY`.
- **Por qué no verifica RAM en Placa al pasar `NEW → READY`:** porque Placa trabaja con **paginación bajo demanda** y los Jobs inician sin memoria asignada (0 páginas hasta su primer `ALLOC`).
- **Disminución de multiprogramación:** cada vez que un Job llega a `EXIT` (ya sea por syscall `EXIT`, `OUT_OF_MEMORY` o error crítico de Storage en `SAVE`/`LOAD`), se notifica `FINALIZAR_JOB` a Placa y se hace `sem_post(&sem_multiprogramacion)`, permitiendo que ingrese el siguiente Job de `NEW`.

#### Planificación de Corto Plazo (`hilo_corto_plazo`)
Espera pasivamente a que haya Jobs en `READY` (mediante `pthread_cond_wait` sobre `cond_hilos_ready`) y a que haya al menos un Core libre (`sem_cores_libres`). Cuando ambos se cumplen, selecciona el próximo PCB según el algoritmo configurado:

1. **FIFO (sin desalojo):** toma el elemento índice `0` de `cola_ready`. Simple, bajo overhead, sin inanición, pero sufre el *efecto convoy* (Jobs cortos esperan detrás de un Job largo CPU-bound).
2. **Round Robin — RR (con desalojo):** toma el primero de `cola_ready` y lanza un hilo temporizador (`hilo_timer_quantum`) con `RR_QUANTUM` ms.
   - **Detalle clave de diseño (`dispatch_id`):** a cada despacho a un Core le asignamos un identificador único monotónico `dispatch_id`. Cuando expira el timer, solo envía `FIN_QUANTUM` al Core si ese Core sigue ocupado **por el mismo `pid` y el mismo `dispatch_id`**.
   - **¿Por qué esto es fundamental?** Sin `dispatch_id`, si el Job 1 se bloquea por Page Fault a los 200 ms, vuelve a `READY` y vuelve a despacharse en el mismo Core antes de que venza el timer viejo de 2000 ms, el timer viejo desalojaría prematuramente la segunda ráfaga del Job 1. Con `dispatch_id`, los timers viejos quedan invalidados apenas el Core devuelve el contexto.
3. **HRRN — Highest Response Ratio Next (sin desalojo):** evalúa todos los PCBs en `cola_ready` calculando su *Response Ratio*:
   $$R = \frac{W + S}{S} = 1 + \frac{W}{S}$$
   donde $W$ es el tiempo transcurrido en `READY` desde su último ingreso y $S$ es la estimación de la próxima ráfaga.
   - **Estimación de ráfagas (media exponencial):** al salir de `EXEC` (por bloqueo, Page Fault o fin), se recalcula:
     $$S_{n+1} = \alpha \cdot T_{\text{real}} + (1 - \alpha) \cdot S_n$$
     - $\alpha$ cercano a `1` prioriza la última ráfaga real (reacciona rápido a cambios).
     - $\alpha$ cercano a `0` prioriza el historial acumulado (suaviza picos).
   - **Por qué HRRN resuelve la inanición de SJF:** en SJF puro, si llegan continuamente Jobs cortos, un Job largo puede esperar indefinidamente (*starvation*). En HRRN, a medida que crece $W$, el numerador sube y el Response Ratio del Job largo termina superando al de los cortos (**aging natural**).
   - **Nota sobre $S$ (`ESTIMACION_INICIAL`):** en la fórmula $1 + W/S$, si `ESTIMACION_INICIAL=0` o si $\alpha=1.0$ y una ráfaga duró `0 ms`, dividir por $S=0$ produciría `NaN` o `inf`; por ello `ESTIMACION_INICIAL` se configura estrictamente positiva ($S_0 > 0$, como `1000` o `2000` ms en las pruebas oficiales).

#### Atención de Syscalls: Bloqueantes vs. No Bloqueantes
- **No bloqueantes (`INIT_JOB`, `ALLOC`, `FREE`):** el Job **no libera el Core** ni cambia de estado. El hilo `atender_core` resuelve la operación (en `ALLOC`/`FREE` derivando a Placa; en `INIT_JOB` creando el nuevo Job en `NEW` tras el ACK de `CREAR_JOB` de Placa) y responde síncronamente al Core para que siga con la siguiente instrucción.
- **Bloqueantes (`LOAD_BATCH`, `LABEL`, `REPORT`, `SAVE_CHECKPOINT`, `LOAD_CHECKPOINT`, `DELETE_CHECKPOINT`):** el Core ya tradujo previamente todo el rango lógico a una lista de pares `[dir_fisica, tamaño]` (lo que dejó esas páginas **lockeadas** en Placa), incrementó el `PC`, devolvió el contexto y liberó el Core. El Planificador guarda el contexto en el PCB, pasa el Job a `BLOCKED`, libera el Core (`sem_post(&sem_cores_libres)`) y deriva el pedido:
  - `LOAD_BATCH` → cola FIFO `cola_loader` + `sem_loader` → hilo dedicado `hilo_servicio_loader`.
  - `LABEL` → cola FIFO `cola_labeler` + `sem_labeler` → hilo dedicado `hilo_servicio_labeler`.
  - `REPORT` → cola FIFO `cola_logger` + `sem_logger` → hilo dedicado `hilo_servicio_logger`.
  - Checkpoints (`SAVE`/`LOAD`/`DELETE`) → hilo dedicado `hilo_manejo_checkpoint` por solicitud, serializando contra Storage con `m_storage_sync`.
  - Al finalizar cualquier operación que operó sobre memoria, el Planificador envía `DESLOCKEO_PAGINAS` a Placa **antes** de mover el PCB de `BLOCKED` a `READY` (o a `EXIT` si falló `SAVE`/`LOAD_CHECKPOINT`).
- **Política de errores en Checkpoints (según consigna):**
  - Error en `SAVE_CHECKPOINT` (FAT llena / directorio lleno / desconexión) → deslockea y **finaliza el Job** (`EXIT`).
  - Error en `LOAD_CHECKPOINT` (inexistente / desconexión) → deslockea y **finaliza el Job** (`EXIT`).
  - Error en `DELETE_CHECKPOINT` (inexistente) → loguea el error, **no finaliza el Job** y lo devuelve a `READY`.

#### Manejo dinámico de Cores (Conexión y Caída en caliente)
- Los Cores se registran en una **lista dinámica** (`ctx->cores`, sin límite fijo de 10 Cores).
- Cuando un Core se desconecta abruptamente (ej. `kill -9` en la prueba de estabilidad) mientras ejecutaba un Job:
  1. `atender_core` detecta `op_code <= 0` en su socket.
  2. Verifica si ese Core tenía un `pid` activo en `EXEC`, lo remueve de `cola_exec`.
  3. Envía `DESLOCKEO_PAGINAS` a Placa para que no queden marcos bloqueados huérfanos.
  4. Reencola el Job a `READY` (con el último contexto consistente) para que otro Core lo retome sin perder el trabajo.

---

### 4.2 Módulo: Core (CPU + MMU)

#### Qué responsabilidad cumple
Simula un procesador que interpreta las instrucciones de los Jobs ejecutando el ciclo `Fetch → Decode → Execute → Check Interrupt` y realiza la traducción de direcciones lógicas a físicas mediante su **MMU**.

#### Registros (teoría vs. TP)
- **Registro de control:** `PC` (`uint32_t`), indica el número de instrucción a buscar en la memoria de instrucciones de Placa.
- **Registros visibles por el usuario:**
  - `P0..P5`: direcciones lógicas de memoria (punteros de trabajo).
  - `AX, BX, CX, DX`: registros numéricos de propósito general (contadores, tamaños, acumuladores).
  - `E1, E2, E3`: registros de operandos de entrenamiento (`FORWARD`, `BACKWARD`, `UPDATE`).

#### Ciclo de Instrucción paso a paso
1. **Fetch:** el Core envía `LEER_INSTRUCCION(jid, PC)` a Placa y recibe la línea de pseudocódigo.
2. **Decode:** parsea el identificador de instrucción y sus hasta 4 parámetros, buscando el handler correspondiente en una tabla de despacho.
3. **Execute:**
   - **Instrucciones básicas** (`NOOP`, `SET`, `SUM`, `SUB`, `JNZ`): operan sobre registros en el Core sin acceder a RAM de usuario.
   - **Instrucciones de entrenamiento** (`FORWARD`, `BACKWARD`, `UPDATE`): operan sobre `uint32_t` (4 bytes) en memoria de usuario usando la MMU.
     - **Regla de idempotencia ante Page Fault:** si una instrucción lee `E1` y `E2` y luego al intentar escribir `E3` en `dir_salida` produce un **Page Fault**, la instrucción va a re-ejecutarse entera cuando vuelva a `EXEC` (porque el `PC` no se incrementa). Por eso, el cálculo se hace en variables locales y la escritura en memoria (`mmu_escribir_memoria`) se intenta **antes** de commitear los nuevos valores en `E1/E2/E3` y el acumulador. Si hay Page Fault, los registros quedan intactos y al reintentar no se suma ni resta dos veces.
   - **Syscalls no bloqueantes** (`ALLOC`, `FREE`, `INIT_JOB`): se envían al Planificador y el Core espera respuesta síncrona sin perder el Job.
   - **Syscalls bloqueantes** (`LOAD_BATCH`, `LABEL`, `REPORT`, `SAVE_CHECKPOINT`, `LOAD_CHECKPOINT`, `DELETE_CHECKPOINT`): las cinco que acceden a memoria traducen primero todo el rango con `traducir_rango_logico()`; si alguna página falta, devuelven `PAGE_FAULT` sin avanzar el `PC`. Si todas están presentes, quedan lockeadas en Placa y se devuelven los pares `[dir_fisica, tam]` al Planificador.
   - **Actualización del `PC`:** se incrementa `PC++` al finalizar `Execute` **solo** si la instrucción completó normalmente (o es una syscall bloqueante exitosa) y no modificó el `PC` por sí misma (`JNZ` tomado). En `Page Fault`, `EXIT` o error, el `PC` **no** se incrementa para que la instrucción fallida se reintente exactamente en el mismo punto.
4. **Check Interrupt:** si el ciclo continúa, el Core espía el socket del Planificador de forma **no bloqueante** (`recv(..., MSG_PEEK | MSG_DONTWAIT)`) y revisa una bandera interna `interrupcion_quantum_pendiente` (por si `FIN_QUANTUM` llegó justo mientras esperaba la respuesta de un `ALLOC`/`FREE`/`INIT_JOB`). Si hay interrupción, desaloja devolviendo el contexto con motivo `FIN_QUANTUM`.
5. **Deslockeo de páginas:** al final de cada instrucción que haya usado la MMU (`ctx->paginas_lockeadas == true`), el Core envía `DESLOCKEO_PAGINAS(jid)` a Placa, **excepto** cuando desaloja por una syscall bloqueante de memoria (`LOAD_BATCH`, `LABEL`, `REPORT`, `SAVE_CHECKPOINT`, `LOAD_CHECKPOINT`), caso en el cual las páginas deben permanecer lockeadas hasta que el Planificador termine el servicio y envíe el deslockeo.

#### Lógica de la MMU y accesos multi-página
- Al arrancar, el Core consulta `PEDIR_TAM_PAGINA` a Placa para no hardcodear el tamaño de página.
- Para cada dirección lógica:
  $$\text{nro\_pagina} = \left\lfloor \frac{\text{dir\_logica}}{\text{tam\_pagina}} \right\rfloor, \qquad \text{desplazamiento} = \text{dir\_logica} \bmod \text{tam\_pagina}$$
- `traducir_rango_logico()` recorre los `tam_total` bytes partiendo el rango cada vez que cruza una frontera de página:
  $$\text{bytes\_en\_pagina} = \min(\text{bytes\_restantes},\ \text{tam\_pagina} - \text{desplazamiento})$$
  generando una lista de segmentos `[dir_fisica, tam_a_leer]`, donde $\text{dir\_fisica} = \text{marco} \times \text{tam\_pagina} + \text{desplazamiento}$.
- Si en cualquiera de las páginas del rango Placa responde marco `-1` (no presente), la MMU aborta la traducción, libera la lista parcial y dispara `PAGE_FAULT` (y el Core deslockea las páginas previas que alcanzó a traducir en esa misma instrucción).

---

### 4.3 Módulo: Placa (Memoria Principal, Paginación y Offload)

#### Qué responsabilidad cumple
Administra la **Memoria de Instrucciones** (diccionario `JID → lista de strings`, sin límite) y la **Memoria de Usuario** (bloque contiguo `void*` de `TAM_MEMORIA` bytes dividido en marcos de `TAM_PAGINA` bytes), junto con el archivo de **Offload** (área de Swap de `TAM_OFFLOAD` bytes).

#### Estructuras administrativas (fuera de la RAM de usuario)
- **Bitmaps (`t_bitarray`):** `frames_libres` (1 bit por marco de RAM) y `offload_libres` (1 bit por bloque del archivo Offload).
- **Tabla de páginas por Job (`tablas_paginas`):** diccionario `JID → t_tabla_pagina` con:
  - `paginas`: lista de descriptores `t_pagina` (`pid`, `nro_pagina`, `frame`, `bloque_offload`, `presente`, `modificado`, `uso`, `lockeado`, `tiempo_carga`).
  - `asignaciones`: diccionario `dir_logica → tamaño` para saber exactamente qué páginas liberar en `FREE`.
- **Tabla invertida auxiliar (`paginas_en_ram[]`):** arreglo indexado por número de marco (`0 .. frames_totales - 1`) que apunta al `t_pagina*` residente en ese marco.
  - **Trade-off justificado:** la tabla por proceso permite traducir `(JID, nro_pagina) → frame` rápidamente, mientras que `paginas_en_ram[]` permite que los algoritmos de reemplazo **global** (`LRU` y `CLOCK-M`) escaneen directamente los marcos físicos en $O(\text{frames})$ sin tener que recorrer las tablas de todos los Jobs.

#### Paginación bajo demanda y Offload
1. **`ALLOC (asignar_espacio)`:** calcula $\lceil \text{tamanio} / \text{tam\_pagina} \rceil$ páginas nuevas alineadas al inicio de página. Verifica disponibilidad en `offload_libres`; si no alcanzan los bloques de Offload, responde `OPERACION_ASIGNAR_ESPACIO_FALLIDO` (y el Planificador finaliza el Job con `OUT_OF_MEMORY`). Si hay espacio, reserva los bloques de Offload, los inicializa en cero y crea las entradas con `presente = false` (**paginación bajo demanda**: todavía no ocupa ningún marco en RAM).
2. **`PEDIR_MARCO (obtener_marco_de_pagina)`:** si `presente == true`, marca `uso = true`, actualiza `tiempo_carga` (para LRU) y activa `lockeado = true`, devolviendo el marco. Si `presente == false`, devuelve `-1` (Page Fault).
3. **`RESOLVER_PAGE_FAULT`:**
   - Busca un marco libre en `frames_libres`.
   - Si la RAM está llena, invoca al algoritmo de reemplazo global (`LRU` o `CLOCK-M`) ignorando cualquier marco con `lockeado == true`.
   - **Optimización del *dirty bit* (`modificado`):** solo si la página víctima tiene `modificado == true`, espera `RETARDO_OFFLOAD` y escribe el contenido del marco en su `bloque_offload` (logueando `Bajada al Offload`). Si la página está limpia (`modificado == false`), se descarta sin escribir a disco porque su copia en Offload sigue vigente.
   - Luego espera `RETARDO_OFFLOAD`, lee el bloque de la página solicitada desde el Offload hacia el marco asignado, marca `presente = true`, `uso = true`, `modificado = false`, actualiza `tiempo_carga` y `paginas_en_ram[marco]`.
4. **Serialización del Offload:** todas las lecturas y escrituras sobre el archivo `offload.dat` están protegidas por `m_offload_file`, simulando un disco de un único cabezal/hilo sin accesos paralelos.

#### Algoritmos de Reemplazo Global
- **LRU (*Least Recently Used*):** elige entre todos los marcos no lockeados aquel con el menor timestamp `tiempo_carga`. Ese timestamp se actualiza en cada traducción (`obtener_marco_de_pagina`), lectura (`procesar_leer_memoria`) y escritura (`procesar_escribir_memoria`).
  - *Teoría:* excelente tasa de aciertos por principio de localidad temporal, pero mayor overhead porque exige actualizar timestamps en cada referencia a memoria.
- **CLOCK-M (Reloj Modificado / Segunda Oportunidad Mejorada):** mantiene un puntero circular `puntero_clock` sobre los marcos físicos y clasifica las páginas no lockeadas según el par `(U, M)` (bit de Uso y bit de Modificado) priorizando sacar páginas no usadas y limpias (que no requieren escritura a Offload):
  1. **Paso 1 (sin modificar bits):** recorre una vuelta completa buscando la primera página no lockeada con `(U=0, M=0)`. Si encuentra una, la elige y avanza `puntero_clock` al marco siguiente.
  2. **Paso 2 (limpiando bit `U`):** si no hubo `(0,0)`, da otra vuelta buscando la primera no lockeada con `(U=0, M=1)`; a cada página no lockeada que descarta en el camino le pone `U = 0`.
  3. **Repetición (segunda pasada):** si aún no encontró víctima (porque todas tenían `U=1`), repite el Paso 1 (ahora encontrará las que eran `(1,0)`, convertidas en `(0,0)`) y si hace falta el Paso 2 (las `(1,1)` convertidas en `(0,1)`). En a lo sumo 2 vueltas completas garantiza encontrar víctima si existe al menos un marco deslockeado.
  - *Teoría:* aproxima el rendimiento de LRU con mucho menos overhead y, al preferir víctimas con `M=0`, reduce escrituras costosas al Swap/Offload.

#### Page Locking y Protección ante Page Faults Duplicados
- **¿Por qué lockeamos páginas?** Cuando un Core traduce páginas para una instrucción o cuando el Planificador va a leer/escribir sobre direcciones físicas en `LOAD_BATCH`, `LABEL`, `REPORT`, `SAVE_CHECKPOINT` o `LOAD_CHECKPOINT`, otro Core concurrente podría generar un Page Fault y reemplazar justo ese marco antes de que el servicio termine, corrompiendo datos de otro Job. Es el equivalente exacto al **bloqueo de marcos para DMA** visto en la unidad de Memoria Virtual y E/S.
- **Protección ante Page Faults repetidos:** en `resolver_page_fault()`, Placa verifica bajo `m_paginacion` si `pag->presente` ya es `true` antes de pedir o reemplazar un marco (evitando duplicar marcos para una misma página) y al reemplazar una víctima limpia explícitamente `paginas_en_ram[frame_victima] = NULL` y `victima->frame = -1`.

---

### 4.4 Módulo: Storage (Filesystem `FAT32_TRAIN` + Journaling WAL)

#### Qué responsabilidad cumple
Persiste los Checkpoints de entrenamiento en un volumen de archivo único (`storage.dat`) de forma duradera entre ejecuciones, garantizando consistencia ante caídas abruptas (`kill -9`) mediante **Journaling (Write-Ahead Logging)** y exponiendo una consola administrativa local (`INFO`, `LS`, `CAT`, `WRITE`, `RM`).

#### Estructura física de `storage.dat`
El archivo se divide en `CANT_BLOQUES` bloques numerados `0 .. CANT_BLOQUES - 1`, cada uno de `TAM_BLOQUE` bytes (accedidos mediante `pread`/`pwrite` respetando `RETARDO_ACCESO_BLOQUE`):

| Región | Bloques | Contenido y Reglas |
| :--- | :--- | :--- |
| **1. Superbloque** | Bloque `0` | Firma de 11 bytes `"FAT32_TRAIN"`, `tam_bloque` (4 B), `cant_bloques` (4 B), `bloques_directorio` (4 B) + padding en ceros hasta completar el bloque 0. Valida identidad del volumen al montar. |
| **2. Tabla FAT** | Desde bloque `1`, ocupa $\lceil (\text{cant\_bloques} \times 4) / \text{tam\_bloque} \rceil$ bloques | Una entrada `uint32_t` por cada bloque del volumen (28 bits útiles, 4 bits altos reservados). Valores especiales: `0x00000000` (libre), `0x0FFFFFFE` (bloque reservado de sistema: superbloque, FAT y directorio), `0x0FFFFFFF` (fin de cadena / EOF). |
| **3. Directorio Raíz** | `BLOQUES_DIRECTORIO` bloques a continuación de la FAT | Entradas contiguas de exactamente **32 bytes**: `estado` (1 B: `0` libre, `1` ocupado), `nombre` (23 B, string terminado en `\0`, máx. 22 chars), `tamanio` (4 B `uint32_t`), `primer_bloque` (4 B `uint32_t`). Capacidad máxima = $(\text{BLOQUES\_DIRECTORIO} \times \text{TAM\_BLOQUE}) / 32$. |
| **4. Bloques de Datos** | Todos los bloques restantes | Almacenan el contenido real de los checkpoints encadenados por la FAT. Un archivo de $N$ bytes ocupa $\lceil N / \text{TAM\_BLOQUE} \rceil$ bloques; el sobrante del último bloque produce **fragmentación interna**, pero nunca existe fragmentación externa porque los bloques no necesitan ser contiguos. |

#### Relación teórica: FAT vs. EXT2 (Inodos)
- En **FAT** (asignación encadenada indexada en tabla central), el directorio guarda el `primer_bloque` y para llegar al bloque $k$ del archivo hay que recorrer la cadena de punteros en la FAT (acceso secuencial simple; acceso aleatorio más lento si la FAT no estuviera cacheada en RAM).
- En **EXT2** (asignación indexada por inodos), cada archivo tiene un inodo con punteros directos e indirectos (simple, doble, triple), ofreciendo acceso directo más rápido y mayor escalabilidad, a costa de más complejidad de metadatos.
- En EntrenadOS, como los checkpoints siempre se leen y escriben completos (`SAVE`/`LOAD` secuenciales) y la tabla FAT entera se mantiene cacheada en RAM, FAT resulta ideal, simple y rápido.

#### Journaling (Write-Ahead Logging — WAL) y Recuperación ante Fallas
Todas las operaciones que mutan el filesystem (`GUARDAR_CHECKPOINT` y `ELIMINAR_CHECKPOINT`) siguen estrictamente el protocolo **WAL en dos fases**, protegido por `fs->mutex`:

1. **Fase 1 — Escritura anticipada en `journal.log`:**
   - Se calcula en memoria el plan completo de cambios (qué bloques se asignan, cuáles se liberan, nueva cadena FAT, nueva entrada de directorio, contenido de bloques). Si falta espacio en FAT o el directorio está lleno, **se rechaza antes de tocar nada** y se informa el error exacto.
   - Se escribe `RECORD_STARTED|<id>`, seguido de cada operación (`OP_FAT`, `OP_DIR`, `OP_WRITE` en hexadecimal).
   - Se espera `RETARDO_COMMIT` ms y se escribe `RECORD_COMMITED|<id>`.
   - Cada escritura al journal hace `fwrite() → fflush() → fsync(fd)` para garantizar que la transacción bajó efectivamente al almacenamiento persistente del SO anfitrión antes de avanzar.
2. **Fase 2 — Aplicación al volumen `storage.dat`:**
   - Recién después del `COMMIT`, se escriben los bloques de datos, las entradas de FAT y el directorio en `storage.dat` (actualizando también la copia en RAM).
   - Al terminar toda la aplicación, se registra `RECORD_APPLIED|<id>` en el journal.

**Recuperación automática al reiniciar Storage (`filesystem_recuperar_journal`):**
Se recorre cronológicamente `journal.log` y se clasifica cada asiento:
- **Sin `COMMIT` (ej. Corte A: `kill -9` antes del commit):** asiento **DESCARTADO**. El volumen quedó intacto con el estado anterior válido (propiedad de **atomicidad**: todo o nada).
- **Con `COMMIT` y `APPLIED`:** asiento **DESCARTADO** (ya estaba completamente aplicado).
- **Con `COMMIT` pero sin `APPLIED` (ej. Corte B: `kill -9` a mitad de escritura en `storage.dat`):** asiento **RE-APLICADO** en su totalidad en orden, forzando `fsync(fs->fd)` en el volumen y escribiendo finalmente `RECORD_APPLIED|<id>`.
- **Por qué deben ser idempotentes las operaciones del journal:** porque un corte puede ocurrir cuando ya se había aplicado el 50% de un asiento (o incluso el 100%, justo antes de escribir `RECORD_APPLIED`). Como cada entrada guarda el **estado destino absoluto** ("Entrada FAT X = valor Y", "Bloque Z = bytes exactos", "Entrada Dir K = atributos exactos") y no deltas relativos, volver a aplicarlo una o más veces produce exactamente el mismo estado final sin corromper nada.

---

## 5. Flujos Completos End-to-End (Cómo responder "contame qué pasa cuando...")

### Flujo A: Un Job ejecuta `LOAD_BATCH` y sufre un `Page Fault` con reemplazo

1. **Planificador** despacha el Job al **Core 1** enviando `EJECUTAR_PROCESO(JID, contexto)`.
2. **Core 1** hace `FETCH` (`LEER_INSTRUCCION` a **Placa**) y recibe `LOAD_BATCH datos.bin P1 CX`.
3. **Core 1 (MMU)** calcula las páginas del rango `[P1, P1+CX)` y pide `PEDIR_MARCO(JID, pag 0)` a **Placa**.
4. Supongamos que la página 0 está presente (Placa la **lockea** y devuelve el marco) pero la página 1 **no está presente**: Placa devuelve `-1`.
5. **Core 1** detecta el **Page Fault**:
   - No incrementa el `PC` (para reintentar `LOAD_BATCH` después).
   - Envía `DESLOCKEO_PAGINAS(JID)` a **Placa** (libera el lock de la página 0 que había alcanzado a traducir).
   - Devuelve `PAGE_FAULT(JID, contexto, pag=1)` al **Planificador** y queda libre.
6. **Planificador** guarda el contexto, recalcula estimación de ráfaga (para HRRN), incrementa `cantPagFault`, pasa el Job de `EXEC → BLOCKED`, libera el Core (`sem_cores_libres`) para que otro Job aproveche la CPU, y lanza `hilo_resolver_page_fault`.
7. `hilo_resolver_page_fault` envía `RESOLVER_PAGE_FAULT(JID, pag=1)` a **Placa**.
8. **Placa** ve que no hay marcos libres → ejecuta `LRU` o `CLOCK-M` sobre marcos no lockeados → elige una víctima (ej. JID 2, pág 3). Si `victima->modificado == true`, espera `RETARDO_OFFLOAD` y la escribe al archivo **Offload** (`Bajada al Offload`). Luego lee del Offload la página 1 del JID 1 al marco liberado (`Subida a Memoria`) y responde `RESOLVER_PAGE_FAULT(JID)`.
9. **Planificador** pasa el Job de `BLOCKED → READY`. Cuando vuelve a `EXEC`, re-ejecuta `LOAD_BATCH`: ahora todas las páginas están presentes, **Placa las lockea**, **Core** incrementa `PC` y devuelve `SYSCALL_LOAD_BATCH(JID, contexto, archivo, lista_df)` **sin deslockear**.
10. `hilo_servicio_loader` en **Planificador** atiende en orden FIFO: espera `RETARDO_LOADER`, lee el archivo local, envía `ESCRIBIR_MEMORIA` a **Placa** (marcando `M=1` y `U=1` en esos marcos), envía `DESLOCKEO_PAGINAS(JID)` a **Placa** y devuelve el Job de `BLOCKED → READY`.

### Flujo B: `SAVE_CHECKPOINT` + Caída abrupta (`kill -9` en Storage)

1. **Core** traduce el rango de memoria del checkpoint (dejando las páginas lockeadas en Placa), incrementa `PC` y desaloja con `SYSCALL_SAVE_CHECKPOINT`.
2. **Planificador** pasa el Job a `BLOCKED` y lanza `hilo_manejo_checkpoint`: lee los bytes desde **Placa** (`LEER_MEMORIA`) y envía `GUARDAR_CHECKPOINT(nombre, tam, bytes)` a **Storage**.
3. **Storage** inicia un asiento en `journal.log` (`RECORD_STARTED`), registra `OP_FAT`, `OP_DIR` y `OP_WRITE` con `fflush + fsync`, espera `RETARDO_COMMIT` y escribe `RECORD_COMMITED`.
   - **Si `kill -9` ocurre ANTES del `COMMIT`:** al reiniciar Storage, `filesystem_recuperar_journal()` descarta el asiento incompleto; el checkpoint previo (si existía) sigue íntegro.
   - **Si `kill -9` ocurre DESPUÉS del `COMMIT` y antes de `APPLIED`:** al reiniciar Storage, re-aplica todas las operaciones del asiento sobre `storage.dat`, ejecuta `fsync` y escribe `RECORD_APPLIED`; el nuevo checkpoint queda 100% consistente.
4. En ejecución normal, **Storage** responde `CHECKPOINT_OK` (o `CHECKPOINT_ERROR` con detalle). **Planificador** envía `DESLOCKEO_PAGINAS` a **Placa** y pasa el Job a `READY` (o a `EXIT` + `FINALIZAR_JOB` si falló el guardado).

---

## 6. Concurrencia, Hilos y Prevención de Deadlocks

### 6.1 Por qué usamos KLT (`pthreads`) y cómo se organizan los hilos

| Módulo | Hilos concurrentes | Rol de cada hilo |
| :--- | :--- | :--- |
| **Planificador** | Hilo principal (`accept`), `hilo_largo_plazo`, `hilo_corto_plazo`, 3 hilos de servicios (`Loader`, `Labeler`, `Logger`), 1 `atender_core` por Core conectado, hilos transitorios (`hilo_timer_quantum`, `hilo_resolver_page_fault`, `hilo_manejo_checkpoint`) | Permite despachar Jobs, recibir eventos de múltiples Cores, ejecutar E/S bloqueante (incluso leer teclado humano en `Labeler`) y resolver Page Faults **en paralelo** sin bloquear el proceso entero. Con ULTs, una llamada bloqueante como `read()` de teclado o `recv()` de red bloquearía a todo el Planificador. |
| **Placa** | Hilo principal (`accept`), 1 `atender_cliente` por cada cliente (Planificador + N Cores), `hilo_consola_placa` (`INFO`/`TLS`) | Atiende pedidos de instrucciones/MMU de múltiples Cores, operaciones del Planificador y consultas interactivas por consola en simultáneo. |
| **Storage** | Hilo principal (`accept`), 1 `atender_cliente` por conexión, `consola_storage` (`INFO`/`LS`/`CAT`/`WRITE`/`RM`) | Atiende peticiones del Planificador y consola local sin bloqueo mutuo. |
| **Core** | Monohilo (bucle principal) | Un Core ejecuta una instrucción por vez en un ciclo secuencial `Fetch → Decode → Execute → Check Interrupt`; chequea interrupciones con `MSG_PEEK | MSG_DONTWAIT` para no necesitar un segundo hilo que compita por el mismo socket. |

### 6.2 Primitivas de sincronización utilizadas (y por qué)
- **Exclusión mutua (`pthread_mutex_t`):** protege cada recurso compartido en secciones críticas cortas:
  - Planificador: `m_new`, `m_ready`, `m_exec`, `m_blocked`, `m_exit`, `m_cores`, `m_loader`, `m_labeler`, `m_logger`, `m_placa_sync`, `m_storage_sync`.
  - Placa: `m_paginacion` (tablas, bitmaps, `paginas_en_ram`, `puntero_clock`), `m_memoria_ram` (buffer contiguo `void*`), `m_offload_file` (acceso exclusivo al archivo Swap).
  - Storage: `fs->mutex` (operaciones atómicas sobre FAT/directorio/volumen), `journal->mutex` (escrituras secuenciales al WAL), `mutex_hilos_cliente` (cierre limpio).
- **Semáforos contadores (`sem_t`):** modelan disponibilidad de recursos y patrón Productor-Consumidor **sin espera activa**:
  - `sem_multiprogramacion` (inicializado en `GRADO_MULTIPROGRAMACION`).
  - `sem_new_jobs`, `sem_cores_libres`, `sem_loader`, `sem_labeler`, `sem_logger` (inicializados en `0`).
- **Variables de condición (`pthread_cond_t`):**
  - `cond_hilos_ready` (asociada a `m_ready`): duerme a `hilo_corto_plazo` cuando `cola_ready` está vacía y lo despierta al encolar un PCB o al iniciar el apagado.
  - `condicion_hilos_cliente` (Storage): espera determinista hasta que todos los hilos de atención terminen antes de destruir el filesystem y el logger.

### 6.3 Cómo prevenimos Deadlocks (las 4 condiciones de Coffman)
Un deadlock requiere simultáneamente: **exclusión mutua**, **retención y espera**, **no desalojo** y **espera circular**. En EntrenadOS atacamos principalmente la **espera circular** y la **retención y espera**:
1. **Ordenamiento estricto de recursos (rompe espera circular):** en Placa, siempre que una operación necesita ambos locks, el orden obligatorio es **`m_paginacion` → `m_memoria_ram`** (nunca a la inversa).
2. **No anidar locks de colas con I/O de red (rompe retención y espera):** nunca retenemos `m_ready` o `m_blocked` mientras esperamos respuestas por socket de Placa o Storage.
3. **Secciones críticas mínimas:** nunca hacemos `printf()` de consola ni `usleep()` de espera de usuario reteniendo mutexes globales de paginación o planificación.

---

### 6.4 Ejemplos Concretos de Resoluciones en el Código (Para Citar "por Arriba" en el Oral)

Esta lista está pensada para cuando el docente repregunta *"¿y eso concretamente dónde y cómo lo implementaron?"*. No tenés que recitar código: con nombrar **qué mecanismo pusiste, en qué función, archivo y módulo** alcanza para demostrar dominio total del TP.

#### Módulo `Planificador`
- **Control de grado de multiprogramación (Productor-Consumidor sin espera activa):** en `hilo_largo_plazo()` de [planificador_sched.c](../planificador/src/planificador_sched.c), pusimos dos semáforos contadores: primero `sem_wait(&ctx->sem_new_jobs)` para dormir hasta que llegue un Job nuevo (señalizado por `ingresar_proceso_al_sistema()` en [proceso.c](../planificador/src/proceso.c)) y después `sem_wait(&ctx->sem_multiprogramacion)` para no superar `GRADO_MULTIPROGRAMACION`. Cuando un Job termina, en `manejar_fin_proceso()` ([planificador_handlers.c](../planificador/src/planificador_handlers.c)) o en `hilo_manejo_checkpoint()` ([planificador_syscalls.c](../planificador/src/planificador_syscalls.c)) hacemos `sem_post(&ctx->sem_multiprogramacion)` para habilitar el siguiente ingreso.
- **Espera pasiva de la cola `READY` y de Cores libres:** en `hilo_corto_plazo()` de [planificador_sched.c](../planificador/src/planificador_sched.c), protegemos `cola_ready` con el mutex `m_ready` y usamos la variable de condición `cond_hilos_ready` (`pthread_cond_wait`) para dormir si no hay Jobs listos; apenas `encolar_en_ready()` agrega un PCB, hace `pthread_cond_signal(&ctx->cond_hilos_ready)`. Luego esperamos un Core disponible con el semáforo contador `sem_cores_libres`, que recibe `sem_post` cuando conecta un Core o cuando uno se libera en `planificador_handlers.c`.
- **Protección contra timers viejos de Round Robin:** en `despachar_proceso_a_core()` y `enviar_interrupcion_si_ejecutando()` de [planificador_core.c](../planificador/src/planificador_core.c), protegemos la lista dinámica `ctx->cores` con el mutex `m_cores` y le asignamos a cada despacho un `dispatch_id` incremental; cuando vence `hilo_timer_quantum()` en [planificador_syscalls.c](../planificador/src/planificador_syscalls.c), solo manda `FIN_QUANTUM` si bajo `m_cores` siguen coincidiendo el `core_id`, el `pid` y el `dispatch_id`.
- **Colas FIFO independientes para los 3 servicios bloqueantes (`Loader`, `Labeler`, `Logger`):** en `manejar_syscalls_bloqueantes()` de [planificador_handlers.c](../planificador/src/planificador_handlers.c), encolamos cada solicitud en `cola_loader` / `cola_labeler` / `cola_logger` protegidas por sus mutexes (`m_loader`, `m_labeler`, `m_logger`) y despertamos a los hilos dedicados (`hilo_servicio_loader`, `hilo_servicio_labeler`, `hilo_servicio_logger` en [planificador_syscalls.c](../planificador/src/planificador_syscalls.c)) mediante los semáforos contadores `sem_loader`, `sem_labeler` y `sem_logger`. Además, `hilo_servicio_logger` asegura recursivamente la creación del directorio padre de `PATH_REPORTES` mediante `asegurar_directorio_padre()` con `mkdir()`.
- **Serialización de los sockets únicos hacia Placa y Storage:** en [planificador_handlers.c](../planificador/src/planificador_handlers.c), [planificador_syscalls.c](../planificador/src/planificador_syscalls.c) y [proceso.c](../planificador/src/proceso.c), cada intercambio petición-respuesta con Placa está envuelto en el mutex `m_placa_sync`, y cada consulta a Storage en `m_storage_sync`, para que dos hilos nunca entremezclen paquetes en el mismo socket TCP.
- **Cálculo real del pico de memoria dinámica:** en `registrar_alloc()` y `registrar_free()` de [proceso.c](../planificador/src/proceso.c), cada PCB lleva un diccionario `asignaciones_activas` (`dir_logica → tamaño`) y un acumulador `tamanioActualMemDinamica` que suma en `ALLOC` y resta en `FREE`, actualizando `tamanioMaxMemDinamica` solo cuando se supera el máximo histórico.
- **Cierre ordenado de hilos planificadores y de servicios:** en `finalizarPlanificador()` ([planificador_init.c](../planificador/src/planificador_init.c)), se marca `ctx->ejecutando = 0`, se despiertan las variables de condición y semáforos, y se hace `pthread_join()` de los hilos planificadores y de servicios antes de liberar colas, mutexes y logger.

#### Módulo `Core`
- **Chequeo de interrupciones sin hilo extra ni espera bloqueante:** en `chequear_interrupciones()` de [ciclo_instruccion.c](../core/src/ciclo_instruccion.c), hacemos `recv(..., MSG_PEEK | MSG_DONTWAIT)` sobre `ctx->socket_planificador` para detectar `FIN_QUANTUM` al cierre de cada instrucción sin frenar la ejecución.
- **Encolado de `FIN_QUANTUM` durante syscalls síncronas:** en `esperar_respuesta_planificador()` de [syscalls.c](../core/src/syscalls.c), si mientras esperamos la respuesta de `ALLOC`, `FREE` o `INIT_JOB` llega un `FIN_QUANTUM`, lo guardamos en la bandera `ctx->interrupcion_quantum_pendiente` y seguimos esperando la respuesta real de la syscall, para luego desalojar prolijamente en `Check Interrupt`.
- **Separación estricta entre `Page Fault` y error de comunicación en MMU:** en [mmu.c](../core/src/mmu.c), diferenciamos `MMU_PAGE_FAULT (-1)` de `MMU_ERROR_COMUNICACION (-2)` (activando `ctx->error_comunicacion`) para que una caída o desconexión de Placa corte limpiamente el ciclo del Core en lugar de confundirse con un fallo de página, acompañado de cierre limpio por señal (`solicitar_cierre_core()` en [core_client.c](../core/src/core_client.c)).
- **Traducción multi-página y deslockeo selectivo:** en `traducir_rango_logico()` de [mmu.c](../core/src/mmu.c), dividimos cualquier acceso que cruce páginas en una lista de segmentos `[dir_fisica, tam]` y marcamos `ctx->paginas_lockeadas = true` en `mmu_traducir()`; luego, en `ejecutar_ciclo_de_instruccion()` ([ciclo_instruccion.c](../core/src/ciclo_instruccion.c)), el Core solo envía `DESLOCKEO_PAGINAS` si `ctx->paginas_lockeadas` está activo y no es una syscall bloqueante de memoria (que la deslockea el Planificador).
- **Idempotencia ante Page Fault en entrenamiento:** en `instr_forward()`, `instr_backward()` e `instr_update()` de [instrucciones.c](../core/src/instrucciones.c), calculamos el resultado en variables locales y ejecutamos `mmu_escribir_memoria()` **antes** de pisar los registros `E1`, `E2`, `E3` y el acumulador del Job; así, si salta un Page Fault en la escritura, el reintento vuelve a calcular exactamente el mismo valor sin duplicar sumas ni restas.

#### Módulo `Placa`
- **Jerarquía estricta de mutexes para evitar *data races* y deadlocks:** en `procesar_leer_memoria()` y `procesar_escribir_memoria()` de [placa_handlers.c](../placa/src/placa_handlers.c), y en `resolver_page_fault()` de [placa_paginacion.c](../placa/src/placa_paginacion.c), siempre adquirimos primero el mutex `m_paginacion` (que protege tablas de páginas, bitmaps y `paginas_en_ram[]`) y recién adentro `m_memoria_ram` (que protege el bloque contiguo `void*` de RAM). Nunca se invierte ese orden.
- **Serialización del archivo Offload (disco de un solo hilo):** en `leer_bloque_offload()` y `escribir_bloque_offload()` de [placa_offload.c](../placa/src/placa_offload.c), envolvemos el `fseek` + `fread`/`fwrite` con el mutex dedicado `m_offload_file`, garantizando que nunca haya dos accesos paralelos al archivo de Swap.
- **Reemplazo global (`LRU` y `CLOCK-M`), *dirty bit* y limpieza de víctima:** en `elegir_victima_lru()`, `elegir_victima_clock_m()` y `reemplazar_pagina_en_ram()` de [placa_paginacion.c](../placa/src/placa_paginacion.c), recorremos la tabla invertida `paginas_en_ram[]` salteando páginas con `lockeado == true`, solo bajamos al Offload si `victima->modificado == true`, limpiamos `paginas_en_ram[frame_victima] = NULL` y `victima->frame = -1`, e ignoramos en `resolver_page_fault()` cualquier pedido duplicado si `pag->presente` ya es `true`.
- **Consola `INFO`/`TLS` thread-safe y manejo de señales con `readline`:** en `hilo_consola_placa()` de [placa_consola.c](../placa/src/placa_consola.c), desactivamos la captura propia de señales de readline (`rl_catch_signals = 0` + `rl_cleanup_after_signal()`) y tomamos `m_paginacion` para recolectar las métricas de frames y Offload, liberando el mutex antes de imprimir por terminal.
- **Confirmación síncrona de creación de Jobs:** en `procesar_crear_job()` de [placa_handlers.c](../placa/src/placa_handlers.c), enviamos un ACK `CREAR_JOB` tras cargar el `.asm` bajo `m_paginacion` y crear la tabla de páginas.

#### Módulo `Storage`
- **Exclusión mutua en operaciones del Filesystem FAT32_TRAIN:** en `filesystem_guardar_checkpoint()`, `filesystem_cargar_checkpoint()`, `filesystem_eliminar_checkpoint()` y `filesystem_cat()` de [filesystem.c](../storage/src/filesystem.c), todas las operaciones sobre la tabla FAT, el directorio raíz y `storage.dat` están protegidas por el mutex `fs->mutex` (y usan `pread`/`pwrite` respetando `RETARDO_ACCESO_BLOQUE`).
- **Durabilidad del Journal (WAL) y escritura atómica secuencial:** en `escribir_linea()` de [journal.c](../storage/src/journal.c), protegemos el archivo `journal.log` con `journal->mutex` y ejecutamos `fwrite()` + `fflush()` + `fsync(journal->fd)` en cada registro (`RECORD_STARTED`, `OP_DIR`, `OP_FAT`, `OP_WRITE`, `RECORD_COMMITED`, `RECORD_APPLIED`). Y en el replay de recuperación (`aplicar_op_write()`, `aplicar_op_fat()`, `aplicar_op_dir()` en [filesystem.c](../storage/src/filesystem.c)), agregamos `fsync(fs->fd)` antes de marcar `RECORD_APPLIED`.
- **Cierre seguro con `poll()`, `shutdown()` de clientes y consola no bloqueante:** en `iniciar_servidor_storage()` y `consola_storage()` de [storage_utils.c](../storage/src/storage_utils.c), usamos `poll()` con timeout de 500 ms tanto en el socket servidor como en `STDIN_FILENO` (incluyendo comando `EXIT`), cerramos sockets cliente activos con `cerrar_sockets_cliente()` (`shutdown`) y esperamos en `esperar_hilos_cliente()` (`hilos_cliente_activos == 0`) antes de destruir el filesystem y el logger.

#### Módulo `Utils` (Librería Compartida)
- **Framing con longitud prefijada y reutilización inmediata de puertos:** en [sockets.c](../utils/src/utils/sockets/sockets.c) configuramos `SO_REUSEADDR` en los sockets servidores para evitar bloqueos por `TIME_WAIT` al reiniciar módulos (clave en las pruebas de crash recovery de Journal) y usamos `MSG_WAITALL` en [protocolo.c](../utils/src/utils/protocolo/protocolo.c) para evitar lecturas TCP fragmentadas.

---

## 7. Problemas Reales que Tuvimos en el TP y Cómo los Arreglamos

> **Tip para el oral:** A los docentes les encanta preguntar *"¿qué problema difícil tuvieron y cómo lo diagnosticaron/resolvieron?"*. Todos los casos de abajo son **bugs reales** que encontramos durante nuestras pruebas, auditoría con Valgrind y pruebas de estrés *red-team*.

### 1. *Self-deadlock* en el Planificador de Corto Plazo
- **Síntoma:** `hilo_corto_plazo` quedaba colgado indefinidamente cuando la cola `READY` se vaciaba en una ventana concurrente justo después de obtener `sem_cores_libres`.
- **Causa raíz (teoría):** el hilo adquiría `m_ready`, detectaba `list_is_empty(cola_ready)` y ejecutaba `continue` **sin liberar `m_ready`**. Al volver al inicio del bucle intentaba tomar de nuevo un mutex no recursivo que ya poseía el mismo hilo → *self-deadlock*.
- **Solución:** liberar `m_ready` antes de devolver `sem_cores_libres` y continuar.

### 2. Condición de carrera entre `FIN_QUANTUM` y Syscalls Síncronas (`ALLOC` / `FREE` / `INIT_JOB`)
- **Síntoma:** bajo Round Robin con quantums cortos, el Core a veces abortaba un Job con error de protocolo en mitad de un `ALLOC`.
- **Causa raíz (teoría):** Planificador y Core compartían un único socket TCP. Si el `hilo_timer_quantum` disparaba `FIN_QUANTUM` justo mientras el Core había enviado `SYSCALL_ALLOC` y esperaba `OPERACION_SYSCALL_ALLOC_EXITOSO`, el `recv()` del `ALLOC` leía el código `FIN_QUANTUM` en lugar de la respuesta del `ALLOC` (desincronización de protocolo / *race condition* en canal compartido). Además, dos hilos del Planificador podían escribir en el mismo socket simultáneamente.
- **Solución:**
  1. En **Planificador**, todas las escrituras al socket de un Core se serializaron con `m_cores`, y además cada despacho lleva un `dispatch_id` único para descartar timers obsoletos.
  2. En **Core**, las syscalls síncronas leen mediante `esperar_respuesta_planificador()`: si en el medio llega un `FIN_QUANTUM`, lo registra en una bandera `interrupcion_quantum_pendiente = true` y sigue leyendo hasta obtener la respuesta real de la syscall; luego `Check Interrupt` consume esa bandera y desaloja ordenadamente al terminar el ciclo.

### 3. *Data race* en accesos a RAM y en la consola `INFO`/`TLS` de Placa
- **Síntoma:** riesgo de lectura inconsistente o *use-after-free* en la prueba de estabilidad cuando se ejecutaban lecturas/escrituras concurrentes o comandos `INFO`/`TLS` mientras otro hilo hacía reemplazos de páginas.
- **Causa raíz (teoría):** `procesar_leer_memoria` y `procesar_escribir_memoria` tomaban solo `m_memoria_ram` pero actualizaban `uso`, `modificado` y `tiempo_carga` en `paginas_en_ram[marco]` sin adquirir `m_paginacion`; y la consola leía las tablas y bitmaps sin ningún lock.
- **Solución:** se impuso la jerarquía única **`m_paginacion` → `m_memoria_ram`** en todos los accesos, y se protegieron `INFO`/`TLS` tomando una instantánea bajo `m_paginacion` (imprimiendo por pantalla fuera del lock).

### 4. Duplicación de marcos ante `Page Fault` repetido y limpieza de víctima en reemplazo
- **Síntoma:** ante escenarios de alta concurrencia o reintentos de `Page Fault` sobre una página que ya había subido a RAM, o al reutilizar un marco reemplazado, podían quedar referencias obsoletas en la tabla invertida.
- **Causa raíz (teoría):** si `resolver_page_fault()` no verificaba si `pag->presente` ya era `true` bajo `m_paginacion`, podía asignarle un segundo marco a la misma página lógica; además, al desalojar una víctima había que limpiar tanto `paginas_en_ram[frame_victima] = NULL` como `victima->frame = -1`.
- **Solución:** se agregó la verificación temprana `if (pag->presente)` bajo `m_paginacion` y la limpieza atómica de los punteros cruzados marco↔página al reemplazar.

### 5. *Thrashing* (Hiperpaginación) observado en pruebas de estrés con RAM insuficiente
- **Síntoma:** al configurar `TAM_MEMORIA=128` (4 frames) o `160` (5 frames) con 2 Cores y 3 Jobs concurrentes que necesitaban 4 páginas cada uno para ejecutar `LOAD_BATCH`, el sistema pasaba todo el tiempo haciendo reemplazos sin avanzar ningún Job.
- **Causa raíz (teoría):** es el fenómeno clásico de **Thrashing** del apunte (`Resumen SO.pdf`, pág. 99): cuando la suma de los *working sets* de los procesos activos supera los marcos físicos disponibles (`GRADO_MULTIPROGRAMACION` demasiado alto para la RAM), los procesos se roban marcos entre sí continuamente y el aprovechamiento de CPU cae a cero.
- **Solución / Aprendizaje:** validamos que con RAM acorde al *working set* concurrente (ej. 8 frames para 2 Jobs activos) el sistema progresa sin errores; además sirvió para confirmar que el Core no crashea aunque haya cientos de Page Faults encadenados.

### 6. Falta de idempotencia ante `Page Fault` en `FORWARD` / `BACKWARD` / `UPDATE`
- **Síntoma:** en la prueba de memoria, los resultados numéricos diferían cuando ocurría un Page Fault al escribir el tercer operando (`dir_salida`).
- **Causa raíz (teoría):** las instrucciones de entrenamiento leen 2–3 operandos, modifican el registro acumulador y escriben el resultado en memoria. Al actualizar primero el acumulador y luego fallar en la escritura a memoria, el `Page Fault` re-ejecutaba la instrucción con el acumulador ya modificado, **duplicando la suma/resta**.
- **Solución:** se realizan primero las lecturas y la escritura en memoria usando variables temporales locales, y recién si todas las traducciones y accesos MMU tuvieron éxito se actualizan los registros del contexto del Job.

### 7. *Race condition* en la creación de Jobs (`CREAR_JOB` sin confirmación)
- **Síntoma:** cuando un Job ejecutaba `INIT_JOB` con Cores libres, el nuevo Job a veces terminaba inmediatamente en `PC 0` con `EXIT` prematuro.
- **Causa raíz (teoría):** el Planificador enviaba `CREAR_JOB` a Placa sin esperar confirmación y encolaba al instante el PCB en `NEW → READY → EXEC`. El Core llegaba a pedir `LEER_INSTRUCCION(PC=0)` antes de que el hilo de Placa terminara de leer el archivo `.asm` del disco.
- **Solución:** `procesar_crear_job()` ahora envía un ACK (`CREAR_JOB`) una vez cargadas las instrucciones y creada la tabla de páginas, y el Planificador espera ese ACK bajo `m_placa_sync` antes de publicar el Job en `NEW`.

### 8. *Race condition* en el temporizador de ejecución de HRRN
- **Síntoma:** en ráfagas muy cortas (o con `RETARDO=0`), HRRN podía omitir actualizar la estimación de próxima ráfaga.
- **Causa raíz:** el temporizador `tiempo_en_ejecucion` se creaba *después* de despachar al Core (llegando tarde si el Core devolvía el contexto antes de que el hilo planificador terminara de instanciar el timer).
- **Solución:** crear `pcb->times->tiempo_en_ejecucion = temporal_create()` *antes* de enviar `EJECUTAR_PROCESO` al Core.

### 9. Comportamiento incorrecto ante fallos de Storage y durabilidad del Journal
- **Síntoma:** ante `FS lleno` o `LOAD_CHECKPOINT` inexistente, los Jobs seguían vivos en `READY`; además en recuperación de Journal las escrituras re-aplicadas no forzaban bajada a disco antes de escribir `RECORD_APPLIED`.
- **Causa raíz:** `hilo_manejo_checkpoint` reencolaba a `READY` sin distinguir tipo de syscall, y las funciones de replay no llamaban `fsync(fs->fd)`.
- **Solución:** `SAVE_CHECKPOINT` y `LOAD_CHECKPOINT` fallidos finalizan el Job (deslockeando páginas, pasando a `EXIT`, notificando `FINALIZAR_JOB` y liberando multiprogramación), mientras `DELETE_CHECKPOINT` fallido solo loguea el error y continúa. Además Storage envía el motivo textual en `CHECKPOINT_ERROR` y aplica `fsync(fs->fd)` en el replay del Journal antes de marcar `RECORD_APPLIED`.

### 10. Bloqueo de `Ctrl+C` (`SIGINT`/`SIGTERM`) en procesos multihilo POSIX y cierre limpio
- **Síntoma:** al enviar `Ctrl+C`/`SIGTERM` mientras los módulos esperaban conexiones o entrada por consola, podían quedar bloqueados en `accept()`/`fgets()` o confundir una desconexión de red con un Page Fault en el Core.
- **Causa raíz (teoría POSIX):**
  1. En procesos multihilo POSIX, una señal dirigida al proceso (`SIGINT`/`SIGTERM`) puede entregarse a cualquier hilo, dejando bloqueado un `accept()` o `fgets()` sin timeout; además `readline` captura señales propias si no se configura `rl_catch_signals = 0`.
  2. En Core, si Placa se cerraba a mitad de una traducción MMU, devolver `-1` hacía que el Core intentara reportar un `Page Fault` falso al Planificador.
- **Solución:**
  1. En Storage, `poll()` con timeout de 500 ms tanto en `accept()` como en `STDIN_FILENO`, `shutdown()` sobre sockets cliente activos (`cerrar_sockets_cliente()`) y espera determinista con variable de condición (`esperar_hilos_cliente()`). En Placa, `rl_catch_signals = 0` y `rl_cleanup_after_signal()`.
  2. En Core, manejador de señal (`solicitar_cierre_core()`) y separación explícita entre `MMU_PAGE_FAULT (-1)` y `MMU_ERROR_COMUNICACION (-2)`.

### 11. Deslockeo innecesario, métricas imprecisas y fugas de memoria (Valgrind)
- **Problemas:** el Core enviaba `DESLOCKEO_PAGINAS` incluso en instrucciones sin acceso a memoria (`SET`, `NOOP`); el pico de memoria dinámica sumaba `ALLOC` sin restar `FREE`; y faltaba liberar `logger`/`config`/sockets al terminar (detectado con Valgrind).
- **Soluciones:** bandera `ctx->paginas_lockeadas` en Core + verificación en Placa; diccionario `asignaciones_activas` en PCB para calcular el pico real; y rutinas completas `finalizar_entorno_*()` verificadas con **0 leaks y 0 errores en Valgrind**.

---

## 8. Banco de Preguntas Frecuentes de Coloquio (con Respuestas Modelo)

### A. Arquitectura, Procesos y Syscalls

1. **¿Cuál es la diferencia entre un Programa y un Proceso en EntrenadOS?**
   Un programa es estático: en nuestro TP es el archivo `.asm` en disco (en `PATH_INSTRUCCIONES`). Un proceso (Job) es dinámico: es una instancia en ejecución creada mediante `INIT_JOB`, con su propio `JID`, su PCB en el Planificador (contexto de registros, estado, métricas) y su propia tabla de páginas y espacio en Offload en Placa. Múltiples Jobs pueden ejecutar el mismo archivo `.asm` sin pisarse porque cada uno tiene su propio contexto y espacio de direcciones lógicas.

2. **¿Qué diferencia hay entre Cambio de Modo y Cambio de Contexto? ¿Dónde se ven en el TP?**
   - *Cambio de modo:* pasar de modo usuario a modo kernel para atender una syscall o interrupción sin necesariamente cambiar de proceso (por ejemplo, cuando el Job pide `ALLOC`, `FREE` o `INIT_JOB`: el Core delega al Planificador pero el Job sigue dueño del Core).
   - *Cambio de contexto (Context Switch):* guardar los registros del proceso saliente en su PCB y cargar los del proceso entrante en la CPU. En el TP ocurre cuando el Core devuelve el contexto (`FIN_QUANTUM`, `PAGE_FAULT`, syscall bloqueante o `EXIT`) y `hilo_corto_plazo` despacha otro PCB a ese Core con `EJECUTAR_PROCESO`.

3. **¿Por qué `ALLOC`, `FREE` e `INIT_JOB` no bloquean al Job, mientras que `LOAD_BATCH`, `LABEL`, `REPORT` y los Checkpoints sí?**
   Porque `INIT_JOB`, `ALLOC` y `FREE` son operaciones administrativas rápidas (no involucran dispositivos de E/S lentos ni interacción humana), por lo que el overhead de desalojar y replanificar sería mayor que esperar la respuesta. En cambio, los servicios (`Loader`, `Labeler`, `Logger`) y `Storage` simulan E/S lenta/bloqueante: bloquear al Job y pasar otro a `EXEC` aprovecha la multiprogramación y evita desperdiciar CPU.

4. **¿Qué ocurre si un Job sufre un Page Fault? ¿Por qué no se incrementa el `PC`?**
   Un Page Fault es una **excepción de tipo fallo** (corregible): la instrucción no pudo completarse porque le faltaba al menos una página en RAM. Por eso el Core devuelve el contexto sin incrementar el `PC`, deslockea las páginas que alcanzó a traducir en esa instrucción, el Planificador bloquea el Job mientras Placa carga la página faltante desde el Offload, y al volver a `EXEC` el Core re-ejecuta la misma instrucción desde cero.

---

### B. Planificación

5. **¿Diferencia entre Multiprogramación y Multiprocesamiento en nuestro TP?**
   - *Multiprogramación:* tener múltiples Jobs activos en memoria/sistema simultáneamente (`READY`, `EXEC`, `BLOCKED`), controlado por `GRADO_MULTIPROGRAMACION` en el planificador de largo plazo. Existe incluso con **1 solo Core**.
   - *Multiprocesamiento:* ejecutar múltiples Jobs en el **mismo instante físico** de tiempo, lo cual ocurre en EntrenadOS cuando conectamos **2 o más Cores** en paralelo.

6. **¿Qué planificadores implementamos y cuál falta respecto al modelo de 7 estados?**
   Implementamos **Largo Plazo** (`NEW → READY` en FIFO según grado de multiprogramación, y liberación en `EXIT`) y **Corto Plazo** (`READY → EXEC` con `FIFO`, `RR` o `HRRN`). No hay **Mediano Plazo** (`SUSPENDED`) a nivel de proceso completo porque el intercambio con disco se resuelve a nivel de páginas individuales bajo demanda en el Offload de Placa.

7. **¿Por qué HRRN evita la inanición (*starvation*) que sufre SJF?**
   Porque SJF prioriza solo la ráfaga estimada $S$, haciendo que un proceso largo nunca ejecute si llegan procesos cortos continuamente. HRRN incorpora el tiempo de espera $W$ en el numerador: $R = (W + S)/S = 1 + W/S$. Mientras un Job largo espera en `READY`, su $W$ crece continuamente (*aging* natural) hasta que su prioridad supera a la de los recién llegados.

8. **¿Qué impacto tiene el parámetro $\alpha$ en la estimación exponencial de HRRN?**
   En $S_{n+1} = \alpha \cdot T_{\text{real}} + (1 - \alpha) \cdot S_n$:
   - Si $\alpha = 1$: ignora la historia y asume que la próxima ráfaga será igual a la última real.
   - Si $\alpha = 0$: ignora la ejecución real y mantiene siempre la `ESTIMACION_INICIAL`.
   - Valores intermedios (como `0.5`) balancean historia y comportamiento reciente. Conviene $\alpha$ bajo para procesos estables y $\alpha$ alto para procesos cambiantes.

9. **En Round Robin, ¿qué pasa si el `RR_QUANTUM` es muy grande o muy chico?**
   - Muy grande: RR degenera en FIFO (peor tiempo de respuesta para Jobs interactivos/cortos).
   - Muy chico: aumenta drásticamente la cantidad de desalojos y *context switches*, disparando el overhead de red/planificación y bajando el rendimiento útil.

10. **¿Por qué agregaron un `dispatch_id` en el timer de Round Robin?**
    Para evitar desalojos espurios. Si un Job sale voluntariamente antes de agotar el quantum (ej. por Page Fault) y luego vuelve al mismo Core antes de que venza el timer del despacho anterior, sin `dispatch_id` el timer viejo coincidiría en `(core_id, pid)` y enviaría un `FIN_QUANTUM` equivocado a la nueva ráfaga.

---

### C. Hilos, Concurrencia y Deadlock

11. **¿Por qué usamos hilos de kernel (`pthreads`/KLT) y no hilos de usuario (ULT)?**
    Porque en nuestros servidores (Planificador, Placa, Storage) los hilos ejecutan syscalls bloqueantes reales de Linux (`accept`, `recv`, `read` de teclado, `pread`/`pwrite` a disco). Con ULTs, al bloquearse un hilo el kernel bloquea al proceso entero; además ULTs no aprovechan múltiples núcleos reales de la máquina anfitriona.

12. **¿Por qué evitaron la espera activa (*busy waiting*) y cómo lo hicieron?**
    Porque un bucle `while` consultando una bandera consume CPU sin hacer trabajo útil. Lo evitamos usando `sem_wait` (para `NEW`, `Cores libres`, `multiprogramación` y las 3 colas de servicios) y `pthread_cond_wait` (para `READY` vacía y cierre de hilos), que ponen al hilo a dormir en el kernel hasta ser despertado por un evento.

13. **¿Cómo protegieron los sockets compartidos sin generar deadlocks?**
    Cada socket compartido (`socket_placa`, `socket_storage`, `core->socket`) tiene un mutex dedicado (`m_placa_sync`, `m_storage_sync`, `m_cores`) tomado solo durante el intercambio atómico petición-respuesta. Nunca se retiene un mutex de cola (`m_ready`, `m_blocked`) mientras se espera I/O o locks de red, y en Placa todos los hilos respetan el orden estricto `m_paginacion → m_memoria_ram`.

14. **¿Por qué las páginas lockeadas no pueden elegirse como víctimas de reemplazo y qué riesgo evita eso?**
    Porque mientras una página está lockeada (`lockeado = true`), un Core o un servicio bloqueante del Planificador (`Loader`, `Labeler`, `Logger`, `Checkpoint`) ya tradujo su dirección lógica a física y está por transferir datos sobre ese marco físico. Si otro hilo concurrente reemplazara ese marco antes de recibir `DESLOCKEO_PAGINAS`, corrompería datos de otro Job (equivalente al *page pinning / I/O interlock* para DMA).

---

### D. Memoria Real, Virtual y Paginación

15. **¿Qué tipo de fragmentación tiene EntrenadOS en memoria y por qué?**
    Al usar **paginación pura**, **no existe fragmentación externa** (cualquier marco libre sirve para cualquier página, sin requerir contigüidad física). Sí existe **fragmentación interna** en la última página de cada `ALLOC` cuando el tamaño pedido no es múltiplo de `TAM_PAGINA` (por ejemplo, pedir 100 bytes con páginas de 64 bytes reserva 2 páginas = 128 bytes, desperdiciando 28 bytes).

16. **¿Qué significa que nuestra memoria virtual sea "asignación dinámica, paginación bajo demanda y alcance global"?**
    - *Asignación dinámica:* la cantidad de marcos que ocupa un Job en RAM varía a lo largo de su vida (no tiene un cupo fijo de marcos).
    - *Paginación bajo demanda:* al hacer `ALLOC`, las páginas se reservan en el Offload con `presente = false` y recién se suben a un marco de RAM cuando el Job las referencia y provoca un Page Fault.
    - *Alcance global:* al necesitar reemplazo, el algoritmo elige la víctima entre **todas las páginas residentes no lockeadas de cualquier Job**, no solo las del Job que sufrió el fallo.

17. **¿Cuál es la diferencia práctica entre LRU y CLOCK-M? ¿Por qué CLOCK-M puede hacer menos bajadas al Offload?**
    - **LRU** elige la página con el último acceso más antiguo sin distinguir si está limpia o modificada (`M`). Además requiere registrar timestamps en cada acceso a memoria.
    - **CLOCK-M** usa solo dos bits (`U` y `M`) y un puntero circular, y prioriza reemplazar páginas `(U=0, M=0)` antes que `(U=0, M=1)`. Al preferir víctimas limpias, evita escrituras costosas al Offload (bajada a disco).

18. **¿Por qué las páginas modificadas (`M=1`) sí se escriben al Offload al reemplazarse y las limpias (`M=0`) no?**
    Porque una página limpia (`M=0`) no cambió desde que se trajo del Offload (o desde su inicialización en cero), así que su copia en disco ya es idéntica a la de RAM; escribirla de nuevo sería I/O redundante. En cambio, una página sucia (`M=1`) tiene cambios que aún no están en Offload y se perderían si se sobreescribe el marco.

19. **¿Qué es el *Page Locking* y con qué concepto de la unidad de E/S se relaciona?**
    Es marcar un marco como no elegible para reemplazo (`lockeado = true`) mientras está siendo operado por una instrucción o un servicio bloqueante. En teoría de E/S corresponde al bloqueo de páginas en memoria durante transferencias **DMA**: como el dispositivo (o en nuestro caso el servicio del Planificador) opera directamente sobre **direcciones físicas** ya traducidas, si el SO reemplazara ese marco a mitad de la transferencia leería o pisaría memoria de otro proceso.

20. **¿Qué es el *Thrashing* y cómo se manifestaría en EntrenadOS?**
    Ocurre cuando la RAM disponible no alcanza para sostener simultáneamente el conjunto de trabajo (*working set*) de los Jobs activos (por ejemplo, `GRADO_MULTIPROGRAMACION` alto con `TAM_MEMORIA` muy chico). Los Jobs se desalojan mutuamente sus páginas antes de terminar una instrucción multi-página, generando una tormenta de Page Faults donde la CPU prácticamente no avanza.

---

### E. Filesystem (`FAT32_TRAIN`), Journaling y E/S

21. **¿Cómo se calcula la ubicación de cada región en `storage.dat` y cuántos checkpoints caben en el directorio?**
    - Bloque `0`: Superbloque (`FAT32_TRAIN`).
    - Bloques de FAT: $\text{bloques\_fat} = \lceil (\text{CANT\_BLOQUES} \times 4) / \text{TAM\_BLOQUE} \rceil$, empezando en el bloque `1`.
    - Directorio: `BLOQUES_DIRECTORIO` bloques a continuación de la FAT; cada entrada ocupa 32 bytes, así que caben $(\text{BLOQUES\_DIRECTORIO} \times \text{TAM\_BLOQUE}) / 32$ checkpoints.
    - Datos: desde `bloque_inicio_datos = 1 + bloques_fat + BLOQUES_DIRECTORIO` hasta `CANT_BLOQUES - 1`.

22. **¿Por qué en FAT32 se dice que las entradas son de 32 bits pero solo se usan 28 bits?**
    Porque los 4 bits más significativos están reservados por especificación del formato FAT32. Con 28 bits se pueden direccionar hasta $2^{28}$ bloques, y los valores centinela son `0x00000000` (libre), `0x0FFFFFFE` (reservado) y `0x0FFFFFFF` (fin de archivo / EOF).

23. **¿Cómo garantiza consistencia el Journaling (WAL) ante un `kill -9` en Storage? Explicá los dos cortes posibles.**
    Porque sigue la regla de *Write-Ahead Logging*: primero se registra el asiento completo en `journal.log` bajando a disco con `fwrite + fflush + fsync` hasta escribir `RECORD_COMMITED`, y **recién después** se modifica `storage.dat` y se marca `RECORD_APPLIED`.
    - **Corte antes de `COMMIT` (Corte A):** `storage.dat` todavía no fue tocado; al reiniciar se descarta el asiento incompleto y sobrevive intacta la versión anterior (**atomicidad**).
    - **Corte entre `COMMIT` y `APPLIED` (Corte B):** `storage.dat` pudo quedar a medio escribir, pero el asiento en `journal.log` está completo en disco; al reiniciar se re-aplica entero con `fsync` y se marca `RECORD_APPLIED` (**durabilidad**).

24. **¿Por qué es obligatorio que las operaciones del Journal sean idempotentes?**
    Porque el sistema puede caerse dos veces seguidas (incluso durante la recuperación) o justo después de aplicar todos los bloques pero antes de escribir `RECORD_APPLIED`. Si re-aplicar una operación produjera un efecto acumulativo (como "sumar 1 bloque"), corrompería el volumen. Como guardamos estados destino absolutos (valor exacto de entrada FAT, entrada de directorio y contenido del bloque), aplicarlo 1 o 10 veces deja exactamente el mismo resultado.

25. **¿Qué diferencia hay entre E/S bloqueante/no bloqueante y síncrona/asíncrona, y cómo se refleja en nuestros servicios?**
    - En **EntrenadOS**, las syscalls `LOAD_BATCH`, `LABEL`, `REPORT`, `SAVE_CHECKPOINT`, `LOAD_CHECKPOINT` y `DELETE_CHECKPOINT` son **bloqueantes y síncronas desde el punto de vista del Job** (el Job no puede avanzar hasta que el servicio termine y lo devuelva a `READY`).
    - Desde el punto de vista del **Core y del Planificador**, la atención está desacoplada mediante hilos y colas FIFO dedicadas por dispositivo (`Loader`, `Labeler`, `Logger`), permitiendo que mientras un Job espera teclado o disco, el Core siga ejecutando otros Jobs sin frenarse.

---

## 9. Hoja de Repaso Rápido (15 minutos antes del oral)

- **Fórmulas clave:**
  - MMU: `nro_pagina = floor(dir_logica / tam_pagina)`, `offset = dir_logica % tam_pagina`, `dir_fisica = marco * tam_pagina + offset`.
  - HRRN estimación: $S_{n+1} = \alpha \cdot T_{\text{real}} + (1 - \alpha) \cdot S_n$.
  - HRRN prioridad: $R = (W + S) / S = 1 + W / S$.
  - FAT tamaño: $\lceil (\text{CANT\_BLOQUES} \times 4) / \text{TAM\_BLOQUE} \rceil$ bloques; entradas directorio: $(\text{BLOQUES\_DIRECTORIO} \times \text{TAM\_BLOQUE}) / 32$.
- **Constantes clave de `FAT32_TRAIN`:** firma `"FAT32_TRAIN"` (11 B), libre `0x00000000`, reservado `0x0FFFFFFE`, fin `0x0FFFFFFF`, entrada directorio `32 B` (`1 + 23 + 4 + 4`).
- **Cuándo deslockea el Core vs. el Planificador:**
  - **Core deslockea:** al finalizar cualquier instrucción de entrenamiento (`FORWARD`/`BACKWARD`/`UPDATE`) o al sufrir un `Page Fault`.
  - **Planificador deslockea:** al finalizar `LOAD_BATCH`, `LABEL`, `REPORT`, `SAVE_CHECKPOINT`, `LOAD_CHECKPOINT` o ante la caída abrupta de un Core.
- **Errores de Storage:** `SAVE` fallido → **EXIT**; `LOAD` fallido → **EXIT**; `DELETE` fallido → **loguea error y sigue en READY**.
- **Reglas del Journal al iniciar:** sin `COMMIT` → **DESCARTADO**; `COMMIT` + `APPLIED` → **DESCARTADO**; `COMMIT` sin `APPLIED` → **APLICADO** (idempotente + `fsync`).
- **Jerarquía de locks en Placa:** siempre `m_paginacion` → `m_memoria_ram` (nunca al revés).
- **Verificación alcanzada:** 144/144 tests unitarios CSpec, 0 leaks / 0 errores en Valgrind en los 4 módulos y 6/6 pruebas finales aprobadas.

---

# Referencias

- Consigna oficial del Trabajo Práctico: [TP 2C2026 - EntrenadOS.pdf](../TP%202C2026%20-%20EntrenadOS.pdf)
- Apunte teórico de la materia (14 unidades): [Resumen SO.pdf](../../Resumen%20SO.pdf)
- Auditoría integral y correcciones aplicadas: [AUDITORIA_FINAL_Y_CORRECCIONES.md](./AUDITORIA_FINAL_Y_CORRECCIONES.md)
- Guía de ejecución de pruebas finales: [GUIA_EJECUCION_PRUEBAS_FINALES.md](./GUIA_EJECUCION_PRUEBAS_FINALES.md)
- Código fuente relevado del repositorio:
  - Protocolo y utilidades: [enum_general.h](../utils/src/utils/dominio/enum_general.h), [sockets.c](../utils/src/utils/sockets/sockets.c), [protocolo.c](../utils/src/utils/protocolo/protocolo.c), [hello.c](../utils/src/utils/hello/hello.c)
  - Planificador: [estructuras_planificador.h](../planificador/src/estructuras_planificador.h), [planificador_sched.c](../planificador/src/planificador_sched.c), [planificador_handlers.c](../planificador/src/planificador_handlers.c), [planificador_syscalls.c](../planificador/src/planificador_syscalls.c), [planificador_core.c](../planificador/src/planificador_core.c), [planificador_init.c](../planificador/src/planificador_init.c), [planificador_server.c](../planificador/src/planificador_server.c), [proceso.c](../planificador/src/proceso.c)
  - Core: [ciclo_instruccion.c](../core/src/ciclo_instruccion.c), [mmu.c](../core/src/mmu.c), [instrucciones.c](../core/src/instrucciones.c), [syscalls.c](../core/src/syscalls.c), [core_handlers.c](../core/src/core_handlers.c)
  - Placa: [placa_paginacion.c](../placa/src/placa_paginacion.c), [placa_handlers.c](../placa/src/placa_handlers.c), [placa_offload.c](../placa/src/placa_offload.c), [placa_consola.c](../placa/src/placa_consola.c), [placa_server.c](../placa/src/placa_server.c)
  - Storage: [filesystem.c](../storage/src/filesystem.c), [journal.c](../storage/src/journal.c), [storage_utils.c](../storage/src/storage_utils.c)
