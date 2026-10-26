# Documentación del Módulo: `placa`

El módulo `placa` oficia como el **Administrador de Memoria Central** del sistema **EntrenadOS**. Administra el espacio de memoria física (RAM simulada), las tablas de páginas de cada proceso (**Job**), el archivo de intercambio a disco (**Offload / SWAP**), los algoritmos de reemplazo de páginas (**CLOCK-M** y **LRU**), la memoria de instrucciones y la consola local de monitoreo.

---

## 1. Fundamentos Teóricos de Sistemas Operativos

### 1.1 Memoria Virtual y Paginación bajo Demanda
El sistema operativo implementa **Memoria Virtual con Paginación bajo Demanda**:
- Los procesos no requieren que la totalidad de su espacio de direcciones resida en memoria principal simultáneamente.
- Cuando un proceso necesita acceder a una dirección lógica cuya página no está cargada en RAM, la MMU detecta la ausencia del bit de presencia y emite una interrupción de **Fallo de Página (Page Fault)**.
- El sistema operativo suspende el proceso, selecciona un marco libre (o ejecuta un algoritmo de reemplazo para desalojar una página víctima hacia el disco), carga la página desde el archivo de Offload a la RAM física, actualiza la tabla de páginas y reanuda el proceso.

### 1.2 Algoritmos de Reemplazo de Páginas
Cuando la memoria física está saturada (todos los marcos ocupados), Placa debe seleccionar qué página desalojar:

#### A. Algoritmo CLOCK Modificado (CLOCK-M)
Utiliza dos bits por página: **Bit de Uso ($U$)** y **Bit de Modificado ($M$)**:
1. **Paso 1**: Recorre el anillo de marcos buscando una página no lockeada con $(U=0, M=0)$. En esta pasada **no modifica los bits**. Si la encuentra, es la víctima ideal (no requiere escritura en disco).
2. **Paso 2**: Si no encuentra, busca $(U=0, M=1)$. En el trayecto, cambia el bit de uso de las páginas visitadas a $U=0$. Si encuentra una, es la víctima (requiere escribir en Offload).
3. **Paso 3 y 4**: Si no encuentra víctima en los pasos 1 y 2, repite el ciclo desde el puntero actual, garantizando encontrar una página puesto que todos los bits $U$ fueron puestos a 0.

#### B. Algoritmo LRU (Least Recently Used)
Asocia a cada página cargada una marca temporal (`tiempo_carga`). Al ocurrir un reemplazo, selecciona la página con el timestamp más antiguo (menor valor numérico).

### 1.3 Bloqueo de Páginas en I/O (Page Locking / Pinning)
Cuando un proceso solicita una operación de Entrada/Salida (ej. lectura desde Storage o transferencia de batches), los buffers de memoria involucrados **se marcan como lockeados (`lockeado = true`)**. Esto evita que el algoritmo de reemplazo desaloje marcos mientras un dispositivo o servicio de red escribe o lee directamente en ellos, previniendo inconsistencias graves en el kernel.

---

## 2. Estructuras de Datos y Modelo Conceptual

### 2.1 Contexto Global de Placa (`t_contexto_placa`)
Ubicación: [`placa/src/placa_utils.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_utils.h#L15-L48)

```c
typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    int socket_cores[10];

    // Configuración de Memoria y Offload
    int tam_memoria;                // Tamaño total en bytes de la memoria RAM
    int tam_pagina;                 // Tamaño fijo de página y marco en bytes
    int retardo_memoria;            // Retardo en milisegundos por acceso a RAM
    char* algoritmo_reemplazo;      // "CLOCK-M" o "LRU"
    char* path_instrucciones;       // Ruta a la carpeta de scripts de Jobs
    char* path_offload;             // Ruta al archivo binario de SWAP
    int tam_offload;                // Tamaño total en bytes del Offload
    int retardo_offload;            // Retardo en milisegundos por acceso al disco

    // Punteros y Estructuras de Gestión
    FILE* archivo_offload;          // Descriptor abierto del archivo binario de swap
    void* memoria_principal;        // Bloque contiguo de memoria RAM simulada (Heap)
    t_bitarray* frames_libres;      // Bitmap de marcos físicos de RAM
    t_bitarray* offload_libres;     // Bitmap de bloques en el archivo Offload
    t_dictionary* tablas_paginas;   // Tablas de páginas indizadas por PID (string)
    t_dictionary* instrucciones_por_pid; // Caché de instrucciones de cada proceso
    void** paginas_en_ram;          // Tabla invertida (mapea cada marco a su t_pagina*)
    int puntero_clock;              // Índice circular para el algoritmo CLOCK
} t_contexto_placa;
```

### 2.2 Entrada de Tabla de Páginas (`t_pagina`)
Ubicación: [`placa/src/placa_paginacion.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.h#L11-L21)

```c
typedef struct {
    int frame;          // Marco físico asignado en RAM (-1 si no está presente)
    int bloque_offload; // Bloque reservado en el archivo Offload
    bool presente;      // Bit de Presencia (P)
    bool modificado;    // Bit de Modificado (M / Dirty Bit)
    bool uso;           // Bit de Uso (U / Referenced Bit)
    bool lockeado;      // Bit de Pinning/Lockeo durante operaciones I/O
    long tiempo_carga;  // Marca temporal para el algoritmo LRU
    int pid;            // Identificador del Job propietario
    int nro_pagina;     // Número correlativo de página lógica del Job
} t_pagina;
```

---

## 3. Análisis Archivo por Archivo

### 3.1 [`main.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/main.c)
* **Qué hace**: Punto de entrada de Placa.
* **Cómo lo hace**:
  1. Valida el paso de `./bin/placa <path_config>`.
  2. Inicializa estructuras de memoria y offload mediante `inicializar_entorno_placa()`.
  3. Lanza el hilo independiente de la consola interactiva con `iniciar_consola_placa()`.
  4. Levanta el servidor multihilo con `iniciar_servidor_placa()` para atender conexiones de Cores y Planificador.

---

### 3.2 [`placa_init.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_init.h) y [`placa_init.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_init.c)
* **Qué hace**: Lee la configuración, aloca la memoria principal simulada y prepara los bitmaps.
* **Cómo lo hace**:
  - Extrae `TAM_MEMORIA`, `TAM_PAGINA`, `RETARDO_MEMORIA`, `ALGORITMO_REEMPLAZO`, `PATH_INSTRUCCIONES`, `PATH_OFFLOAD`, `TAM_OFFLOAD` y `RETARDO_OFFLOAD`.
  - Reserva el espacio contiguo de RAM física: `ctx->memoria_principal = calloc(1, ctx->tam_memoria)`.
  - Inicializa el archivo binario de SWAP llamando a `inicializar_archivo_offload()`.
  - Configura los diccionarios `tablas_paginas` e `instrucciones_por_pid`.
  - Llama a `inicializar_paginacion()`.

---

### 3.3 [`placa_offload.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_offload.h) y [`placa_offload.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_offload.c)
* **Qué hace**: Administra el almacenamiento persistente secundario de páginas desalojadas.
* **Cómo lo hace**:
  1. `inicializar_archivo_offload`: Abre o crea el archivo binario en `path_offload` en modo `"w+b"`, truncándolo a exactamente `tam_offload` bytes mediante `ftruncate()`.
  2. `leer_bloque_offload(ctx, nro_bloque, destino)`:
     - Protegido por el mutex `m_offload_file` para evitar que hilos concurrentes modifiquen el offset con `fseek`.
     - Calcula el offset: `nro_bloque * tam_pagina`.
     - Posiciona el cabezal con `fseek(..., SEEK_SET)` y lee con `fread()`.
  3. `escribir_bloque_offload(ctx, nro_bloque, buffer)`:
     - Protegido por el mutex `m_offload_file`.
     - Posiciona el cabezal en el bloque y ejecuta `fwrite(buffer, 1, tam_pagina, archivo)`.
     - Llama a `fflush()` para asegurar la persistencia en el disco.
  4. `limpiar_archivo_offload`: Cierra el descriptor `FILE*` de forma segura.

---

### 3.4 [`placa_paginacion.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.h) y [`placa_paginacion.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.c)
* **Qué hace**: Motor de paginación, tablas de páginas, reemplazos y resolución de Page Faults con exclusión mutua (`m_paginacion`).
* **Cómo lo hace**:
  1. `crear_job_en_memoria(ctx, pid)`:
     - Crea la entrada en `tablas_paginas` con una lista vacía de `t_pagina*` bajo `m_paginacion`.
     - Lee el script de instrucciones del Job desde el disco y lo almacena en `instrucciones_por_pid`.
  2. `asignar_espacio(ctx, pid, tamanio)`:
     - Bajo `m_paginacion`, calcula cuántas páginas contiguas requiere el tamaño solicitado: $\lceil \frac{\text{tamanio}}{\text{tam\_pagina}} \rceil$.
     - Busca bloques libres contiguos en el archivo Offload mediante `bitarray_test_bit(ctx->offload_libres, ...)`.
     - Crea las estructuras `t_pagina` marcadas con `presente = false`.
     - Retorna la dirección lógica inicial.
  3. `obtener_marco_de_pagina(ctx, pid, nro_pagina)`:
     - Bajo `m_paginacion`: si la página existe y `presente == true`, actualiza el bit de uso (`pag->uso = true`) y retorna el marco asignado.
     - Si no está presente, retorna `-1` (señal de Page Fault para la MMU).
  4. `resolver_page_fault(ctx, pid, nro_pagina)`:
     - Protegido por `m_paginacion` y `m_memoria_ram`.
     - Busca un marco físico libre en RAM en `frames_libres`.
     - Si todos los marcos están ocupados, invoca a `reemplazar_pagina_en_ram()`: selecciona una víctima con `elegir_victima_reemplazo()` (CLOCK-M o LRU), escribe la víctima al Offload si estaba modificada, marca la víctima como ausente y asigna su marco al nuevo solicitante.
     - Aplica el retardo de Offload (`usleep(retardo_offload * 1000)`).
     - Carga el contenido desde el Offload al marco físico de RAM bajo `m_memoria_ram`.
     - Marca la nueva página como `presente = true`, `uso = true` y actualiza la tabla invertida.
  5. `deslockear_paginas(ctx, pid)`: Recorre todas las páginas del Job y limpia `pag->lockeado = false` bajo `m_paginacion`.
  6. `finalizar_job_en_memoria(ctx, pid)`: Libera todos los marcos ocupados en RAM, limpia los bits del Offload y destruye la tabla de páginas bajo `m_paginacion`.

---

### 3.5 [`placa_handlers.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.h) y [`placa_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c)
* **Qué hace**: Atiende las peticiones binarias recibidas por red con sincronización de memoria RAM.
* **Cómo lo hace**:
  - `procesar_pedir_tam_pagina`: Devuelve un entero de 4 bytes con `ctx->tam_pagina`.
  - `procesar_leer_instruccion`: Extrae `jid` y `pc`, busca la línea de texto en `ctx->instrucciones_por_pid` bajo `m_paginacion` y la envía empaquetada al Core.
  - `procesar_pedir_marco`: Ejecuta `obtener_marco_de_pagina()` y devuelve el número de marco o `-1`.
  - `procesar_resolver_page_fault`: Dispara `resolver_page_fault()`.
  - `procesar_leer_memoria` y `procesar_escribir_memoria`: Aplican el retardo de acceso a RAM (`usleep(retardo_memoria * 1000)`). Bajo el mutex `m_memoria_ram`, realizan la lectura/escritura física directa con `memcpy()` sobre `ctx->memoria_principal + dir_fisica` y actualizan `pag->uso` / `pag->modificado`, garantizando consistencia contra reemplazos simultáneos de marcos.
  - `procesar_asignar_espacio` y `procesar_liberar_espacio`: Gestionan la memoria de usuario para `ALLOC` y `FREE`.

---

### 3.6 [`placa_server.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_server.h) y [`placa_server.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_server.c)
* **Qué hace**: Servidor multihilo concurrente.
* **Cómo lo hace**:
  - Abre el socket de escucha en `PUERTO_ESCUCHA`.
  - En un bucle infinito, acepta conexiones entrantes con `aceptar_pedidos()`.
  - Recibe el handshake inicial para identificar si el cliente es un Core (registrando su `id_core`) o el Planificador.
  - Lanza un hilo independiente (`pthread_create`) por cada cliente para procesar sus peticiones concurrentes sin interbloquear el sistema.

---

### 3.7 [`placa_consola.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_consola.h) y [`placa_consola.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_consola.c)
* **Qué hace**: Consola interactiva por teclado local.
* **Cómo lo hace**:
  - Lee comandos mediante `readline()` o `fgets()`.
  - Comando `METRICAS`: Recorre los bitmaps `frames_libres` y `offload_libres` calculando la cantidad de marcos ocupados y libres en RAM física, y de bloques ocupados y libres en el archivo de Offload, imprimiendo un resumen en pantalla.

---

## 4. Requisitos y Logs Obligatorios de la Consigna

En el documento de consigna (`TP 2C2026 - EntrenadOS.pdf`, pág. 26):
* **Creación de Job**: `"## PID: <PID> - Tamaño: <TAM> - Páginas: <CANT_PAGS>"`
* **Destrucción de Job**: `"## PID: <PID> - Destrucción de Job"`
* **Acceso a Tabla de Páginas**: `"## PID: <PID> - Acceso a Tabla de Páginas - Página: <PAGINA> - Marco: <MARCO>"`
* **Reemplazo de Página**: `"## PID: <PID> - Reemplazo - Página: <PAGINA_SWAP_OUT> a Offload - Víctima: PID <PID_VICTIMA> Página <PAGINA_VICTIMA> (Marco <MARCO>)"`
* **Acceso a Memoria RAM**: `"## PID: <PID> - Acción: <LEER/ESCRIBIR> - Dirección Física: <DIR_FISICA> - Tamaño: <TAM>"`

---

## 5. Configuración y Tests Unitarios

* **Archivo de Configuración (`placa.config`)**:
  - `PUERTO_ESCUCHA`: Puerto de red local para recibir conexiones.
  - `TAM_MEMORIA`: Tamaño total de la memoria RAM (en bytes).
  - `TAM_PAGINA`: Tamaño de página y marco (en bytes).
  - `RETARDO_MEMORIA`: Tiempo de retardo en ms por cada acceso a RAM.
  - `ALGORITMO_REEMPLAZO`: Algoritmo de víctima (`CLOCK-M` o `LRU`).
  - `PATH_INSTRUCCIONES`: Directorio base donde se ubican los scripts de pseudocódigo.
  - `PATH_OFFLOAD`: Ruta del archivo binario de swap.
  - `TAM_OFFLOAD`: Tamaño máximo del archivo de offload (en bytes).
  - `RETARDO_OFFLOAD`: Tiempo de retardo en ms por cada acceso a swap.
* **Tests Unitarios en [`placa/tests/`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/tests)**:
  - 6 archivos de prueba correspondientes a los 6 `.c` del módulo.
  - 16 casos de prueba unitaria ejecutables con `make -C placa test` (16/16 éxitos).
