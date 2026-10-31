# Documentación del Módulo: `core`

El módulo `core` simula la **Unidad Central de Procesamiento (CPU)** del sistema distribuido **EntrenadOS**. Interpreta y ejecuta las instrucciones de los procesos (**Jobs**), gestiona los registros de la arquitectura, traduce direcciones lógicas a físicas mediante su unidad de manejo de memoria (**MMU**) comunicándose con **Placa**, y atiende interrupciones de fin de quantum y llamadas al sistema (**Syscalls**) coordinadas por el **Planificador**.

---

## 1. Fundamentos Teóricos de Sistemas Operativos

### 1.1 Modelo de Von Neumann y Ciclo de Instrucción
El procesador opera según el ciclo clásico de Von Neumann compuesto por 4 fases secuenciales:
```
┌─────────────┐     ┌──────────────┐     ┌───────────────┐     ┌───────────────────┐
│ 1. FETCH    │ ──> │  2. DECODE   │ ──> │  3. EXECUTE   │ ──> │ 4. CHECK INTERRUPT│
└─────────────┘     └──────────────┘     └───────────────┘     └───────────────────┘
```
1. **Fetch**: Obtención de la siguiente instrucción a partir de la dirección indicada por el contador de programa (**`PC`**). En EntrenadOS, la memoria de código reside en Placa, por lo que el Core solicita la línea de instrucción por socket.
2. **Decode**: Análisis léxico y sintáctico del string recibido, separando el mnemónico de los operandos.
3. **Execute**: Despacho de la operación (aritmética, saltos, manipulación de memoria o llamada al sistema).
4. **Check Interrupt**: Inspección no bloqueante de señales pendientes enviadas por el Kernel (ej. vencimiento de quantum o desalojo voluntario).

### 1.2 MMU y Paginación Pura
El espacio de direcciones lógicas del proceso se encuentra dividido en **páginas** de tamaño fijo ($S$), y la memoria física de Placa en **marcos o frames** del mismo tamaño:
$$\text{Número de Página} = \left\lfloor \frac{\text{Dirección Lógica}}{\text{Tamaño de Página}} \right\rfloor$$
$$\text{Desplazamiento (Offset)} = \text{Dirección Lógica} \pmod{\text{Tamaño de Página}}$$
$$\text{Dirección Física} = (\text{Número de Marco} \times \text{Tamaño de Página}) + \text{Offset}$$

Si la página no tiene un marco asignado en memoria física o no está presente, la MMU genera una trampa de hardware (**Page Fault**), suspendiendo la ejecución del Job y devolviendo el contexto al Planificador para que Placa cargue la página desde el archivo de Offload (SWAP).

### 1.3 Llamadas al Sistema (Syscalls) y Desalojo
Las instrucciones como `ALLOC`, `FREE`, `LOAD_BATCH`, `LABEL`, `REPORT` y `CHECKPOINT` constituyen pedidos de servicio que el proceso usuario no puede resolver por sí mismo. El Core empaqueta los parámetros del Job, actualiza el `PC` y desaloja el proceso devolviendo el control al Planificador.

---

## 2. Estructuras de Datos y Modelo Conceptual

### 2.1 Contexto del Core (`t_contexto_core`)
Ubicación: [`core/src/estructuras_core.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/estructuras_core.h#L10-L18)

Mantiene el estado global del hilo/proceso del Core:
```c
typedef struct {
    int id_core;                 // Identificador único del Core (ej. 0, 1, 2...)
    t_config* config;            // Archivo de configuración core.config
    t_log* logger;               // Logger exclusivo (CORE_<id>.log)
    int socket_planificador;     // Socket de conexión al Planificador
    int socket_placa;            // Socket de conexión a la Memoria (Placa)
    uint32_t pagina_fault;       // Dirección de la página causante del último Page Fault
    uint32_t tam_pagina;         // Tamaño de página obtenido de Placa vía handshake
} t_contexto_core;
```

### 2.2 Job en Ejecución (`t_job_actual`)
Ubicación: [`core/src/estructuras_core.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/estructuras_core.h#L20-L26)

Contiene la información temporal del proceso asignado en el ciclo actual:
```c
typedef struct {
    uint32_t jid;                        // Job ID (PID)
    t_contexto_ejecucion* ctx_ejecucion; // Puntero a registros (PC, AX..DX, P0..P5, E1..E3)
    t_list* syscall_fisicas;             // Lista de traducciones físicas para I/O
    char syscall_param[256];             // Parámetro auxiliar de la syscall
} t_job_actual;
```

---

## 3. Análisis Archivo por Archivo

### 3.1 [`main.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/main.c)
* **Qué hace**: Punto de entrada del ejecutable.
* **Cómo lo hace**:
  1. Valida los argumentos por línea de comandos: `./bin/core <path_config> <id_core>`.
  2. Invoca a `inicializar_entorno_core()` para cargar configuraciones y loggers.
  3. Llama a `conectar_con_servidores_core()` para enlazarse con Placa y el Planificador.
  4. Entra en el bucle principal de escucha con `iniciar_ciclo_y_esperar_fin()`.

---

### 3.2 [`core_init.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/core_init.h) y [`core_init.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/core_init.c)
* **Qué hace**: Carga la configuración, crea los logs y establece los sockets iniciales.
* **Cómo lo hace**:
  - `validar_y_cargar_configuracion`: Lee `IP_PLANIFICADOR`, `PUERTO_PLANIFICADOR`, `IP_PLACA`, `PUERTO_PLACA` y `LOG_LEVEL`. Crea el archivo de log nombrado dinámicamente `CORE_<id>.log`.
  - `conectar_con_planificador`: Conecta al puerto del Planificador y envía el `HANDSHAKE` con el ID del Core.
  - `conectar_con_placa`: Conecta a Placa, realiza el handshake y solicita síncronamente el tamaño de página (`PEDIR_TAM_PAGINA`), almacenándolo en `ctx->tam_pagina`.

---

### 3.3 [`core_client.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/core_client.h) y [`core_client.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/core_client.c)
* **Qué hace**: Bucle de despacho que espera órdenes del Planificador.
* **Cómo lo hace**:
  - `iniciar_ciclo_y_esperar_fin`: Ejecuta un bucle bloqueante con `recibir_operacion(ctx->socket_planificador)`.
  - Cuando recibe `EJECUTAR_PROCESO`, invoca a `procesar_ejecutar_proceso()`.
  - Si el Planificador se desconecta (retorno $\le 0$), rompe el bucle y cierra ordenadamente el Core.

---

### 3.4 [`core_handlers.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/core_handlers.h) y [`core_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/core_handlers.c)
* **Qué hace**: Desempaqueta el mensaje de asignación de CPU.
* **Cómo lo hace**:
  - `procesar_ejecutar_proceso`: Lee mediante `buffer_read_int` el JID y con `buffer_read_contexto` el estado íntegro de los 14 registros de CPU.
  - Inicializa la estructura `t_job_actual` y dispara `ejecutar_ciclo_de_instruccion(&job, ctx)`.

---

### 3.5 [`ciclo_instruccion.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/ciclo_instruccion.h) y [`ciclo_instruccion.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/ciclo_instruccion.c)
* **Qué hace**: Orquestador central del ciclo de instrucción y manejo de interrupciones.
* **Cómo lo hace**:
  1. `ejecutar_ciclo_de_instruccion(job, ctx)`:
     - Bucle `while(desalojar == CONTINUAR_CICLO)`.
     - **Fetch**: Llama a `fetch()`, solicitando la instrucción a Placa para el `PC` actual. Emite log obligatorio.
     - **Incremento de PC**: Avanza `job->ctx_ejecucion->PC++`.
     - **Decode**: Descompone la cadena con `decode()`.
     - **Execute**: Ejecuta la instrucción con `execute()`.
     - **Check Interrupt**: Si no hubo desalojo por la instrucción misma, consulta `chequear_interrupciones()`.
     - Si hay desalojo (Page Fault, Quantum, Exit, Syscall), llama a `devolver_contexto_a_planificador()`.
  2. `fetch(job, ctx)`:
     - Envía paquete `LEER_INSTRUCCION` a Placa indicando `jid` y `PC`.
     - Recibe el buffer con el string de la instrucción.
  3. `decode(char* texto)`:
     - Limpia retornos de carro (`\r\n`).
     - Realiza `string_split(texto, " ")` separando identificador y hasta 4 parámetros.
  4. `chequear_interrupciones(ctx, jid)`:
     - Realiza `recv(ctx->socket_planificador, &op, sizeof(int), MSG_PEEK | MSG_DONTWAIT)`.
     - Si detecta `FIN_QUANTUM`, consume el código y retorna `DESALOJO_FIN_QUANTUM`.
     - Si no hay datos (`EWOULDBLOCK` / `EAGAIN`), retorna `CONTINUAR_CICLO` sin bloquear el hilo.

---

### 3.6 [`instrucciones.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/instrucciones.h) y [`instrucciones.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/instrucciones.c)
* **Qué hace**: Tabla de despacho de instrucciones y rutinas de ejecución aritmética y de control.
* **Cómo lo hace**:
  - `instruction_get_by_name`: Mapea nombres (ej. `"SET"`, `"SUM"`, `"SUB"`, `"JNZ"`, `"NOOP"`, `"EXIT"`, `"FORWARD"`, `"BACKWARD"`, `"UPDATE"`) a punteros a función `t_instr_handler`.
  - `instr_set`: Asigna constantes o valores de registros origen en el registro destino.
  - `instr_sum`: Realiza `dest = dest + origen`.
  - `instr_sub`: Realiza `dest = dest - origen`.
  - `instr_jnz`: Evalúa si el registro parámetro es distinto de 0. En caso afirmativo, actualiza el `PC` al valor numérico destino (bifurcación).
  - `instr_noop`: Espera el retardo configurado sin alterar estado.
  - `instr_exit`: Retorna `DESALOJO_EXIT` para terminar el proceso.
  - Instrucciones de Machine Learning (`FORWARD`, `BACKWARD`, `UPDATE`): Realizan lecturas y escrituras de matrices de pesos y gradientes a través de la MMU en la memoria de usuario de Placa.

---

### 3.7 [`mmu.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/mmu.h) y [`mmu.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/mmu.c)
* **Qué hace**: Traduce direcciones lógicas a físicas y gestiona transferencias de bytes con Placa.
* **Cómo lo hace**:
  1. `mmu_traducir`:
     - Calcula `pagina = dir_logica / tam_pagina` y `offset = dir_logica % tam_pagina`.
     - Envía a Placa la petición `PEDIR_MARCO` con `jid` y `pagina`.
     - Si Placa responde con marco `-1`, significa **Page Fault**: registra `ctx->pagina_fault = pagina` y retorna `-1`.
     - Si responde un marco válido, calcula `dir_fisica = marco * tam_pagina + offset` y retorna `0`.
  2. `traducir_rango_logico`:
     - Cuando una estructura o string atraviesa múltiples páginas, calcula el fragmento en la primera página (`tam_primera_pag`), traduce cada página subsiguiente y devuelve una lista de estructuras `t_traduccion_fisica` con los pares `(dir_fisica, bytes_a_transferir)`.
  3. `mmu_leer_memoria` y `mmu_escribir_memoria`:
     - Envían peticiones `LEER_MEMORIA` y `ESCRIBIR_MEMORIA` por socket a Placa y emiten los logs obligatorios de acceso a memoria física.

---

### 3.8 [`registros.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/registros.h) y [`registros.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/registros.c)
* **Qué hace**: Acceso tipado e independiente del layout a los registros del CPU.
* **Cómo lo hace**:
  - `leer_registro`: Compara el nombre contra `"PC"`, `"AX"`, `"BX"`, `"CX"`, `"DX"`, `"P0"`..`"P5"`, `"E1"`..`"E3"` y retorna su valor `uint32_t`.
  - `asignar_valor_a_registro`: Modifica el campo exacto de la estructura.
  - `es_registro`: Valida si una cadena de texto es un registro válido o un valor inmediato.
  - `obtener_valor_parametro`: Si el operando es un registro, retorna su contenido; si es una constante numérica (ej. `"120"`), ejecuta `atoi()` y retorna el número.

---

### 3.9 [`syscalls.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/syscalls.h) y [`syscalls.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/syscalls.c)
* **Qué hace**: Handlers para las instrucciones de tipo syscall del TP.
* **Cómo lo hace**:
  - `syscall_alloc`: Solicita a Placa la asignación de un bloque contiguo de memoria. Si Placa tiene memoria disponible, escribe la dirección lógica base en el registro indicado por parámetro; si no hay espacio, desaloja con error de falta de memoria.
  - `syscall_free`: Envía orden de liberación de páginas al Planificador.
  - Syscalls bloqueantes (`syscall_load_batch`, `syscall_label`, `syscall_report`, `syscall_save_checkpoint`, `syscall_load_checkpoint`, `syscall_delete_checkpoint`): Traducen las direcciones lógicas de los parámetros con la MMU, preparan la lista de direcciones físicas y devuelven el código de desalojo correspondiente al Planificador.

---

## 4. Requisitos y Logs Obligatorios de la Consigna

En el documento de consigna (`TP 2C2026 - EntrenadOS.pdf`, pág. 21):
* **Fetch de Instrucción**:
  `"## PID: <PID> - FETCH - Program Counter: <PC>"`
* **Instrucción Ejecutada**:
  `"## PID: <PID> - Ejecutando: <INSTRUCCION> - <PARAMETROS>"`
* **Lectura de Memoria**:
  `"## PID: <PID> - Acceso a Memoria: LEER - Dirección Física: <DIR_FISICA> - Valor: <VALOR>"`
* **Escritura de Memoria**:
  `"## PID: <PID> - Acceso a Memoria: ESCRIBIR - Dirección Física: <DIR_FISICA> - Valor: <VALOR>"`
* **Page Fault**:
  `"## PID: <PID> - Page Fault detectado en dirección lógica: <DIR_LOGICA>"`

---

## 5. Configuración y Tests Unitarios

* **Archivo de Configuración (`core.config`)**:
  - `IP_PLANIFICADOR`: IP del servidor Planificador.
  - `PUERTO_PLANIFICADOR`: Puerto de escucha del Planificador.
  - `IP_PLACA`: IP del servidor Placa.
  - `PUERTO_PLACA`: Puerto de escucha de Placa.
  - `LOG_LEVEL`: Nivel de log (`DEBUG`, `INFO`, `WARNING`, `ERROR`).
* **Tests Unitarios en [`core/tests/`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/tests)**:
  - 8 archivos de prueba correspondientes a los 8 `.c` del módulo.
  - 31 casos de prueba unitaria ejecutables con `make -C core test` (31/31 éxitos).
