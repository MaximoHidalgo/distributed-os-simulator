# Documentación del Módulo: `utils`

El módulo `utils` es una biblioteca estática compartida (`libutils.a`) utilizada transversalmente por todos los módulos del sistema (**Core**, **Placa**, **Planificador** y **Storage**). Centraliza las estructuras de datos comunes, el protocolo de serialización binaria sobre TCP, la abstracción de sockets de red y las rutinas de inicialización y sincronización de arranque (Handshake).

---

## 1. Fundamentos Teóricos de Sistemas Operativos

### 1.1 Comunicación Interprocesos Distribuida (IPC)
En sistemas distribuidos, los procesos residen en espacios de direcciones independientes y, potencialmente, en máquinas físicas diferentes. Por ello, los mecanismos de memoria compartida o señales locales no aplican para la interacción global.
`utils` implementa **Sockets de Berkeley sobre TCP/IP (`SOCK_STREAM`)**:
- **Orientado a conexión**: Garantiza orden de entrega, control de congestión y retransmisión ante pérdidas.
- **Naturaleza de flujo (Byte Stream)**: TCP no respeta los límites de los mensajes de aplicación. Si un emisor realiza dos llamadas a `write()` de 10 bytes cada una, el receptor puede recibir una sola lectura de 20 bytes o dos de 5 y 15 bytes.

### 1.2 Protocolización y Enmarcado (Framing)
Para solventar la naturaleza continua de TCP, `utils` define un protocolo de aplicación con **longitud prefijada (Length-Prefixed Framing)**:
```
┌─────────────────┬──────────────────────┬─────────────────────────────────┐
│ op_code (4B)    │  buffer_size (4B)    │  stream payload (size bytes)    │
│ (uint32 / int)  │  (int)               │                                 │
└─────────────────┴──────────────────────┴─────────────────────────────────┘
```
1. Primero se lee exactamente el `op_code` (4 bytes).
2. Luego se lee el `size` de la carga útil (4 bytes).
3. Finalmente se realiza una lectura forzada de exactamente `size` bytes (`recv(..., MSG_WAITALL)`).

### 1.3 Serialización y Deserialización (Marshaling / Unmarshaling)
Las arquitecturas de memoria en C manejan alineación de estructuras (*padding*) y punteros en memoria RAM que carecen de sentido al viajar por un cable de red. La serialización transforma estructuras complejas (como `t_contexto_ejecucion` o cadenas de caracteres dinámicas) en una secuencia contigua y empaquetada de bytes sin punteros crudos.

---

## 2. Estructuras de Datos y Modelos Conceptuales

### 2.1 Contexto de Ejecución (`t_contexto_ejecucion`)
Ubicación: [`utils/src/utils/dominio/estructuras_comunes.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/dominio/estructuras_comunes.h#L6-L23)

Representa la imagen exacta de los registros internos de la CPU para un proceso (**Job**):
```c
typedef struct {
    uint32_t PC;                    // Program Counter (Puntero a próxima instrucción)
    uint32_t P0, P1, P2, P3, P4, P5;// Registros de Propósito General (4 bytes c/u)
    uint32_t AX, BX, CX, DX;        // Registros de Datos de Operación Aritmética
    uint32_t E1, E2, E3;            // Registros de Estado / Syscalls
} t_contexto_ejecucion;
```

### 2.2 Buffers Dinámicos y Lectores
Ubicación: [`utils/src/utils/protocolo/protocolo.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/protocolo/protocolo.h#L11-L22)

```c
typedef struct {
    int size;      // Cantidad total de bytes en stream
    void* stream;  // Puntero al bloque contiguo en el Heap
} t_buffer;

typedef struct {
    t_buffer* buffer; // Referencia al buffer origen
    int offset;       // Cursor de lectura actual en bytes
} t_buffer_reader;
```

---

## 3. Análisis Archivo por Archivo

### 3.1 [`enum_general.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/dominio/enum_general.h)
* **Qué hace**: Define un espacio de nombres numérico unificado para todo el sistema distribuido.
* **Cómo lo hace**:
  - **Identificadores de Módulo**: `CORE`, `PLACA`, `STORAGE`, `PLANIFICADOR`.
  - **Operaciones de Protocolo**: `HANDSHAKE`, `MENSAJE`, `EJECUTAR_PROCESO`, `LEER_INSTRUCCION`, `PEDIR_MARCO`, `RESOLVER_PAGE_FAULT`, `LEER_MEMORIA`, `ESCRIBIR_MEMORIA`, `GUARDAR_CHECKPOINT`, `CARGAR_CHECKPOINT`, `ELIMINAR_CHECKPOINT`, `PEDIR_TAM_PAGINA`.
  - **Respuestas**: `HANDSHAKE_EXITOSO`, `HANDSHAKE_FALLIDO`, `EJECUTANDO_PROCESO`, `CPU_OCUPADO`, `FIN_QUANTUM`, `PAGE_FAULT`, `FIN_PROCESO`, `FINALIZAR_PROCESO`, `LIBERAR_CONTEXTO_EJECUCION`.
  - **Llamadas al Sistema**: `SYSCALL_LOAD_BATCH`, `SYSCALL_LABEL`, `SYSCALL_REPORT`, `SYSCALL_INIT_JOB`, `SYSCALL_SAVE_CHECKPOINT`, `SYSCALL_LOAD_CHECKPOINT`, `SYSCALL_DELETE_CHECKPOINT`.

---

### 3.2 [`hello.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/hello/hello.h) y [`hello.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/hello/hello.c)
* **Qué hace**: Provee funciones auxiliares de inicialización de configuración, loggers estándar y protocolo de enlace inicial (**Handshake**) entre cualquier cliente y servidor.
* **Cómo lo hace**:
  1. `preparacionConfig(t_config** config, char* path)`:
     - Llama a `config_create(path)` de las Commons. Valida que el puntero devuelto no sea `NULL`, abortando con mensaje de error explícito si el archivo no existe o no tiene permisos.
  2. `preparacionLogger(t_config* config, t_log** logger, char* name)`:
     - Extrae las claves `LOG_LEVEL` y `PATH_LOG` del archivo de configuración. Inicializa el logger con `log_create()`.
  3. `realizar_handshake(int socket_conexion, int modulo_id, int id_opcional)`:
     - El cliente empaqueta el código de operación `HANDSHAKE` seguido de su identificador (`modulo_id`) y un ID secundario opcional (como el índice del Core).
     - Espera la respuesta síncrona del servidor mediante `recibir_operacion()`. Retorna `HANDSHAKE_EXITOSO` (1) o `HANDSHAKE_FALLIDO` (0). Si el par cierra la conexión durante el envío, captura el fallo y retorna `-1`.
  4. `recibir_handshake(int socket_cliente, int* modulo_id, int* id_opcional)`:
     - Utilizado por el servidor inmediatamente después de `accept()`. Desempaqueta los campos e informa qué módulo se acaba de conectar.

---

### 3.3 [`protocolo.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/protocolo/protocolo.h) y [`protocolo.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/protocolo/protocolo.c)
* **Qué hace**: Motor de serialización y deserialización que gestiona memoria dinámica mediante buffers contiguos y cursores seguros.
* **Cómo lo hace**:
  1. `buffer_create()` / `buffer_destroy(t_buffer*)`:
     - Asigna una estructura `t_buffer` con `size = 0` y `stream = NULL`.
     - `destroy` libera tanto `stream` como el envoltorio `buffer`.
  2. `buffer_add(t_buffer* buffer, void* payload, int size)`:
     - Realiza `realloc(buffer->stream, buffer->size + size)`.
     - Ejecuta `memcpy(buffer->stream + buffer->size, payload, size)`.
     - Incrementa `buffer->size += size`.
  3. Serializadores Específicos:
     - `buffer_add_int` y `buffer_add_uint32`: Almacenan enteros de 4 bytes.
     - `buffer_add_string`: Primero almacena la longitud `len` (int) y luego exactamente `len` bytes correspondientes al string con su terminador.
     - `buffer_add_contexto(buffer, ctx)`: Serializa en un único bloque continuo de 56 bytes los 14 registros de `t_contexto_ejecucion`.
  4. Deserialización Segura con `t_buffer_reader`:
     - `buffer_reader_create(buffer)`: Inicializa `offset = 0`.
     - `buffer_read(reader, size)`: Valida límites (`offset + size <= buffer->size`). Copia en un buffer destino y avanza `offset += size`.
     - `buffer_read_string(reader)`: Lee el tamaño de la cadena y aloca memoria dinámica para retornar el string desempaquetado.
     - `buffer_read_contexto(reader)`: Reconstruye los 14 registros en una estructura local y la retorna por valor.

---

### 3.4 [`sockets.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/sockets/sockets.h) y [`sockets.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/sockets/sockets.c)
* **Qué hace**: Capa de abstracción sobre las llamadas al sistema del subsistema de red de Linux (`sys/socket.h`, `netdb.h`).
* **Cómo lo hace**:
  1. `abrir_conexion(char* puerto)` (Servidor):
     - Configura `struct addrinfo` con `AI_PASSIVE`, `AF_UNSPEC`, `SOCK_STREAM`.
     - Resuelve interfaces locales mediante `getaddrinfo(NULL, puerto, &hints, &server_info)`.
     - Crea el file descriptor con `socket()`.
     - Aplica `setsockopt(..., SO_REUSEPORT, ...)` para permitir re-enlace rápido sin esperar el estado `TIME_WAIT`.
     - Llama a `bind()` y pone el socket en escucha con `listen(..., SOMAXCONN)`.
  2. `conectar(char* ip, char* puerto)` (Cliente):
     - Resuelve la IP y puerto del servidor remoto con `getaddrinfo()`.
     - Ejecuta `connect()`. Retorna el file descriptor del socket o `-1` en caso de error.
  3. `enviar_paquete(int socket, int op_code, t_buffer* payload)`:
     - Construye un bloque único contiguo: `op_code` (4B) + `payload->size` (4B) + `payload->stream`.
     - Realiza una llamada atómica a `send()` para evitar intercalado de bytes en sockets concurrentes. Libera el buffer payload.
  4. `recibir_buffer(int socket_cliente)`:
     - Lee el tamaño `int size` mediante `recv(..., sizeof(int), MSG_WAITALL)`.
     - Si el tamaño es mayor a 0, aloca `stream = malloc(size)` y ejecuta `recv(..., stream, size, MSG_WAITALL)` garantizando la lectura completa del paquete.

---

## 4. Requisitos de la Consigna Oficial (Checkpoint 1)

En el documento de consigna (`TP 2C2026 - EntrenadOS.pdf`, pág. 34):
> *"Check de Control Obligatorio 1: Conexiones y Serialización. Se deberá validar que todos los módulos sean capaces de conectarse entre sí, intercambiar mensajes de handshake y serializar/deserializar estructuras de datos básicas sin fugas de memoria."*

El módulo `utils` cumple íntegramente este requisito al garantizar:
1. Conexiones bidireccionales entre Core $\leftrightarrow$ Placa, Core $\leftrightarrow$ Planificador, Planificador $\leftrightarrow$ Placa y Planificador $\leftrightarrow$ Storage.
2. Formato estándar para el intercambio de Handshake de módulos con validación de ID de Core.
3. Serialización simétrica de contextos de ejecución (`t_contexto_ejecucion`).

---

## 5. Compilación y Suite de Tests Unitarios

* **Compilación**: El archivo [`utils/Makefile`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/Makefile) genera la biblioteca estática `lib/libutils.a` mediante:
  ```bash
  make -C utils
  ```
* **Tests Unitarios**:
  - [`test_hello.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/tests/test_hello.c) (5 tests): Carga de config, inicialización de logs, handshake exitoso y fallido, corte abrupto.
  - [`test_protocolo.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/tests/test_protocolo.c) (6 tests): Primitivas de buffer, enteros, cadenas, streams y contexto de registros.
  - [`test_sockets.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/tests/test_sockets.c) (4 tests): Validación de descriptores, conexiones y manejo de sockets cerrados.
  - **Ejecución**: `make -C utils test` (15/15 tests exitosos).
