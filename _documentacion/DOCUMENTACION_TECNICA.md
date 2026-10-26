# Documentación Técnica y Conceptual del Proyecto (EntrenadOS)

Este documento recopila de manera detallada todas las explicaciones conceptuales, decisiones de diseño, estructuras de datos, mecanismos de red/sockets y configuraciones de compilación tratadas en el proyecto.

---

## 1. Módulo Placa (Memoria)

### 1.1 Estructura Principal: `t_contexto_placa`
Ubicación: [`placa/src/placa_utils.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_utils.h#L15-L48)

Actúa como el **"Objeto Global de Estado"** del módulo Placa (que oficia de Memoria en el sistema). Contiene la configuración cargada, las conexiones activas por socket, el espacio contiguo de memoria RAM física simulada, las estructuras de paginación y el swap a disco (offload).

```c
typedef struct {
    t_config* config;
    t_log* logger;
    int socket_servidor;
    int socket_cores[10];

    // Nuevos campos de configuración para Memoria y Offload
    int tam_memoria;
    int tam_pagina;
    int retardo_memoria;
    char* algoritmo_reemplazo;
    char* path_instrucciones;
    char* path_offload;
    int tam_offload;
    int retardo_offload;

    // Archivo de Offload
    FILE* archivo_offload;

    // Estructuras Paginación
    void* memoria_principal;
    void* bitarray_mem_raw;
    t_bitarray* frames_libres;

    void* bitarray_off_raw;
    t_bitarray* offload_libres;

    t_dictionary* tablas_paginas;
    t_dictionary* instrucciones_por_pid;
    
    // Inverted page table for replacement algorithms
    void** paginas_en_ram; 
    int puntero_clock;
} t_contexto_placa;
```

#### Desglose por áreas de responsabilidad:

#### A. Infraestructura base y conectividad
* **`t_config* config`**: Puntero a la estructura de configuración generada por `so-commons-library` tras leer el archivo `.config`.
* **`t_log* logger`**: Instancia de logueo de eventos mínimos y de depuración (`PLACA.log`).
* **`int socket_servidor`**: Descriptor de archivo (file descriptor) del socket pasivo de escucha donde la Placa espera conexiones entrantes del Planificador y los Cores.
* **`int socket_cores[10]`**: Array de sockets de hasta 10 Cores conectados concurrentemente. Permite hacer difusión (*broadcast*) de señales de control, como el fin de ciclo a los núcleos activos.

#### B. Parámetros de configuración
* **`int tam_memoria`**: Tamaño total de la memoria RAM física en bytes (`TAM_MEMORIA`).
* **`int tam_pagina`**: Tamaño de página y frame/marco en bytes (`TAM_PAGINA`). Determina la granularidad del esquema de paginación.
* **`int retardo_memoria`**: Tiempo de retardo en milisegundos (`usleep(retardo * 1000)`) que simula la latencia de acceso al bus de memoria física en operaciones de lectura/escritura.
* **`char* algoritmo_reemplazo`**: Identificador del algoritmo de desalojo para páginas en RAM: `"LRU"` o `"CLOCK-M"`.
* **`char* path_instrucciones`**: Ruta al directorio base donde se encuentran los archivos de pseudocódigo/instrucciones de los Jobs.
* **`char* path_offload`**: Ruta del archivo binario en el sistema de archivos local utilizado como espacio de intercambio (swap / offload).
* **`int tam_offload`**: Tamaño total del archivo de swap en bytes (`TAM_OFFLOAD`).
* **`int retardo_offload`**: Tiempo de retardo en milisegundos para simular los tiempos de acceso a disco/medio secundario en swap-in y swap-out.

#### C. Archivo de Offload (Swap)
* **`FILE* archivo_offload`**: Descriptor de flujo estándar (`stdio`) hacia el archivo de offload abierto en modo binario de lectura y escritura (`"wb+"`).

#### D. Estructuras de Paginación en RAM
* **`void* memoria_principal`**: Puntero al bloque contiguo de `tam_memoria` bytes reservado con `malloc()`. Representa la RAM física donde se efectúan los `memcpy` de datos de los procesos.
* **`void* bitarray_mem_raw`**: Buffer de bytes en memoria dinámica que da sustento físico a los bits del bitmap de marcos de RAM.
* **`t_bitarray* frames_libres`**: Bitmap provisto por `so-commons` para administrar la disponibilidad de los marcos de memoria física (0 = libre, 1 = ocupado).

#### E. Estructuras de Paginación en Offload (Swap)
* **`void* bitarray_off_raw`**: Buffer crudo en heap que almacena los bytes del bitmap de bloques del archivo de swap.
* **`t_bitarray* offload_libres`**: Bitmap para llevar el seguimiento de bloques libres y ocupados en el archivo de offload.

#### F. Diccionarios de Proceso
* **`t_dictionary* tablas_paginas`**: Mapea `PID` (string) hacia la estructura [`t_tabla_pagina`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.h#L24) que contiene la lista de páginas virtuales del Job (`t_list* paginas`) y sus asignaciones dinámicas.
* **`t_dictionary* instrucciones_por_pid`**: Mapea `PID` (string) hacia una lista (`t_list*`) con las cadenas de texto de cada instrucción del archivo de programa, indexables por su Program Counter (PC).

#### G. Algoritmos de Reemplazo y Tabla Invertida
* **`void** paginas_en_ram`**: **Tabla Invertida de Páginas**. Array de punteros de longitud igual a la cantidad de frames totales (`tam_memoria / tam_pagina`). Cada posición `paginas_en_ram[frame_index]` apunta a la estructura `t_pagina*` que reside actualmente en ese marco (o `NULL` si está libre).
* **`int puntero_clock`**: Manecilla circular del algoritmo Clock Modificado que guarda el índice del último marco evaluado.

---

### 1.2 Gestión de Bitmaps en Commons: `bitarray_mem_raw`
En la biblioteca `so-commons-library`, la función de inicialización:
```c
t_bitarray* bitarray_create_with_mode(char* bitarray, size_t size, t_bit_numbering mode);
```
**no aloca memoria interna para el mapa de bits**, sino que requiere que el programador le entregue un bloque de memoria previamente reservado.

```
+--------------------------------------------------------+
|                      Memoria Heap                      |
|                                                        |
|  ctx->bitarray_mem_raw  ──► [ 00000000 | 00000000 ]    |  (bytes crudos)
|                                  ▲                     |
|                                  │ puntero interno     |
|  ctx->frames_libres     ──► { bitarray: ──┘, ... }     |  (struct t_bitarray)
+--------------------------------------------------------+
```

#### ¿Por qué se guardan ambos punteros en el contexto?
1. **Vida útil en el Heap**: Si se utilizara un arreglo local en la pila (stack) de la función de inicio, al retornar la función la memoria quedaría corrupta.
2. **Liberación completa (Prevención de Memory Leaks)**: Al finalizar el módulo, `bitarray_destroy(ctx->frames_libres)` destruye únicamente el envoltorio de la commons, pero **no libera el buffer de datos original**. Por eso es mandatorio hacer:
   ```c
   bitarray_destroy(ctx->frames_libres);
   free(ctx->bitarray_mem_raw);
   ```

---

### 1.3 Tabla Invertida: ¿Por qué `void** paginas_en_ram`?

Una tabla de páginas tradicional pertenece a un proceso y traduce `Página Virtual -> Marco Físico`.
La **Tabla Invertida** (Inverted Page Table) es global al sistema y mapea `Marco Físico -> Página Virtual / Proceso`.

#### Niveles de indirección:
* `void`: Tipo incompleto.
* `void*`: Puntero simple (apunta a una dirección donde vive una estructura `t_pagina`).
* `void**`: Puntero a puntero. Almacena la dirección base de un bloque contiguo en memoria que aloja múltiples punteros `void*`.

```c
ctx->paginas_en_ram = malloc(sizeof(void*) * frames_totales);
```

```
paginas_en_ram (void**)
       │
       ▼
  ┌─────────────┬─────────────┬─────────────┬─────────────┐
  │   void*     │   void*     │   void*     │   void*     │  <- Array de punteros
  │  Frame 0    │  Frame 1    │  Frame 2    │  Frame 3    │
  └──────┬──────┴──────┬──────┴──────┬──────┴──────┬──────┘
         │             │             │             │
         ▼             ▼             ▼             ▼
      t_pagina      t_pagina        NULL        t_pagina
      (PID: 1,      (PID: 2,      (Libre)       (PID: 1,
       Pag: 0)       Pag: 4)                     Pag: 1)
```

#### Ventajas en el TP:
1. **Acceso $O(1)$ en lecturas/escrituras**: Cuando la CPU envía una dirección física `df`, la Placa calcula el marco como `df / tam_pagina` y recupera instantáneamente la página mediante `ctx->paginas_en_ram[marco]` para encender los bits de `uso = true` y `modificado = true`.
2. **Evaluación veloz de víctimas**: Para algoritmos como LRU o Clock-M, no es necesario recorrer todos los procesos ni todas sus páginas; se itera directamente sobre los marcos físicos en RAM.

---

### 1.4 Manejo del Archivo de Offload (Swap)

#### Prealocación de tamaño fijo:
En [`placa/src/placa_offload.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_offload.c#L18-L21):
```c
fseek(ctx->archivo_offload, ctx->tam_offload - 1, SEEK_SET);
fputc('\0', ctx->archivo_offload);
fflush(ctx->archivo_offload);
```
* **Mecánica**: Desplaza el puntero del archivo hasta el byte final (`tam_offload - 1`) y escribe un byte nulo (`\0`).
* **Objetivo**: Obliga al sistema de archivos del sistema operativo a expandir el tamaño del archivo en disco de forma contigua/preasignada, rellenando implícitamente los bytes intermedios con ceros. Esto evita que accesos directos posteriores mediante `fseek()` y `fread()` a bloques arbitrarios fallen por estar fuera del límite del archivo.

#### Lectura de bloques (Swap-In):
```c
void leer_bloque_offload(t_contexto_placa* ctx, int numero_bloque, void* destino) {
    fseek(ctx->archivo_offload, numero_bloque * ctx->tam_pagina, SEEK_SET);
    fread(destino, 1, ctx->tam_pagina, ctx->archivo_offload);
}
```
* `fread` recibe el buffer de destino en RAM física (`memoria_principal + frame * tam_pagina`), lee `tam_pagina` elementos de 1 byte cada uno desde la posición calculada en disco y vuelca la información a la memoria principal.

---

### 1.5 Flujo de Resolución de un Page Fault
Implementado en [`resolver_page_fault()`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.c#L226-L247):

```
                   [ Petición de Marco ]
                             │
                             ▼
                ¿Página presente en RAM?
                   /                 \
               SÍ /                   \ NO
                 ▼                     ▼
          Devuelve Marco          [ PAGE FAULT ]
                                       │
                                       ▼
                             ¿Hay Marco libre?
                               /             \
                           SÍ /               \ NO
                             ▼                 ▼
                       Asigna Marco      [ Algoritmo Reemplazo ]
                             │           (LRU o CLOCK-M)
                             │                 │
                             │                 ▼
                             │           Swap-Out víctima -> Offload
                             │           (Marca presente = false)
                             │                 │
                             ├─────────────────┘
                             ▼
                 [ Swap-In desde Offload ]
                 Leer bloque disco -> RAM[marco]
                             │
                             ▼
                 Actualizar metadatos página:
                 - frame = marco
                 - presente = true
                 - uso = true
                 - modificado = false
                 - tiempo_carga = timestamp actual
                             │
                             ▼
                 Actualizar tabla invertida:
                 paginas_en_ram[marco] = &pagina
```

---

## 2. Redes, Protocolo y Sockets

### 2.1 Petición y Respuesta: `procesar_pedir_tam_pagina`
En [`placa/src/placa_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c#L67-L73):
```c
void procesar_pedir_tam_pagina(t_contexto_placa* ctx, int socket_cliente) {
    t_buffer* buffer = recibir_buffer(socket_cliente);
    t_buffer* resp_buf = buffer_create();
    buffer_add_int(resp_buf, ctx->tam_pagina);
    enviar_paquete(socket_cliente, PEDIR_TAM_PAGINA, resp_buf);
    buffer_destroy(buffer);
}
```

### 2.2 ¿Por qué `recibir_buffer(socket_cliente)` es obligatorio?
Aunque el mensaje `PEDIR_TAM_PAGINA` no contenga parámetros útiles dentro de su payload, el emisor envía un paquete estructurado a través de TCP:
1. `op_code` (4 bytes - `int`) -> Consumido por el despachador en el switch mediante `recibir_operacion()`.
2. `size` (4 bytes - `int`) -> Tamaño del payload (incluso si es 0).
3. `stream` ($N$ bytes) -> Datos crudos del buffer.

Si no se invoca `recibir_buffer()`, los 4 bytes del campo `size` y los datos del stream **quedan retenidos en la cola de recepción del socket TCP en el Kernel**. Al llegar la siguiente petición, el servidor llamará a `recibir_operacion()` y leerá erróneamente esos bytes sobrantes en lugar del nuevo código de operación, corrompiendo la comunicación permanentemente.

### 2.3 Mecánica de `recv()` a nivel Kernel
```
[Proceso Remoto] ──(Red/TCP)──► [Cola en Kernel de Linux (Socket Buffer)]
                                           │
                                           │ recv(fd, dst, cant, MSG_WAITALL)
                                           ▼
                                 [Memoria de tu Proceso en C]
```
1. `recv` es una llamada al sistema (*syscall*) bloqueante. Con el flag `MSG_WAITALL`, el Kernel no devuelve el control al proceso hasta que se hayan acumulado en el buffer del socket exactamente la cantidad de bytes requerida.
2. Al completarse la lectura, los bytes son copiados desde el espacio del Kernel al espacio de memoria del usuario y **son retirados de la cola de recepción**.

---

## 3. Arquitectura y Dependencias Limpias

### 3.1 Desacoplamiento entre Módulos
En el archivo [`core/src/registros.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/registros.h#L5) se encontraba originalmente:
```c
#include "planificador/src/proceso.h"
```
Esto genera un **acoplamiento indebido** entre módulos independientes: el módulo Core dependía directamente de un archivo interno del Planificador para obtener la definición de `t_contexto_ejecucion`.

### 3.2 Ubicación correcta de tipos compartidos
La definición canónica de estructuras comunes pertenece a la biblioteca compartida:
[`utils/src/utils/dominio/estructuras_comunes.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/src/utils/dominio/estructuras_comunes.h#L7-L22):
```c
typedef struct {
    uint32_t PC;
    uint32_t P0;
    uint32_t P1;
    ...
} t_contexto_ejecucion;
```
La regla de diseño de sistemas distribuidos en C establece que **ningún módulo ejecutable debe incluir headers privados de otro módulo ejecutable**. Las estructuras compartidas deben residir siempre en la biblioteca común (`utils`).

---

## 4. Compilación, Enlace y Entorno (Make, Readline, Xterm)

### 4.1 Error de Linker `-lreadline`
Al compilar con `make all`:
```text
/usr/bin/x86_64-linux-gnu-ld.bfd: no se puede encontrar -lreadline: No existe el archivo o el directorio
collect2: error: ld returned 1 exit status
```

* **Causa**: El linker (`ld`) buscaba la biblioteca dinámica `libreadline.so`. En sistemas Debian/Ubuntu, las bibliotecas se dividen en:
  - Paquete Runtime (`libreadline8`): Contiene únicamente `libreadline.so.8` para ejecutar programas ya compilados.
  - Paquete Desarrollo (`libreadline-dev`): Contiene los archivos de cabecera (`readline.h`) y el symlink `libreadline.so -> libreadline.so.8` necesario para que `gcc` enlace nuevos ejecutables.
* **Solución**: `sudo apt install libreadline-dev`.

### 4.2 Análisis del Enunciado Oficial (`TP 2C2026 - EntrenadOS.pdf`)
* La palabra `readline` **no aparece en ninguna parte del PDF de la consigna**.
* El enunciado especifica para Placa y Storage:
  > *"La Placa / El Storage deberá implementar una **consola por stdin**, soportando los siguientes comandos..."*
* El módulo `storage` implementó su consola con la función estándar `fgets(linea, sizeof(linea), stdin)` sin depender de librerías de terceros.
* El módulo `placa` utilizó `readline()` y `add_history()` en [`placa_consola.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_consola.c#L25).

### 4.3 Rastreo de Historial Git
Mediante `git log -S "readline"`, se verificó que la configuración en todos los `settings.mk`:
```makefile
LIBS=utils commons pthread readline m
```
provino del commit inicial de la plantilla:
* **Commit**: `ceb02fad59753cbd0bf7823816aeb88bb1fed83f`
* **Autor**: `utnso-inscripciones[bot]`
* **Fecha**: `Wed Aug 26 18:10:13 2026`
* **Motivo**: Es el template genérico que entrega la cátedra de Sistemas Operativos, preparado para su Máquina Virtual oficial donde `libreadline-dev` viene preinstalado.

### 4.4 Ejecución Automática de Módulos (`make run` y `make stop`)
En el [`Makefile`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/Makefile#L5):
```makefile
TERMINAL = xterm -hold -e bash -c
```
* **`make all`**: Solo compila con `gcc`, no requiere `xterm`.
* **`make run`**: Lanza cada módulo en ventanas independientes mediante `xterm`. El parámetro `-hold` es crítico porque evita que la ventana se cierre si un módulo finaliza abruptamente con error o Segfault, permitiendo inspeccionar la traza de logs.
* **`make stop`**: Detiene todos los procesos concurrentes con `killall`. El prefijo `-` antes del comando (`-killall`) indica a `make` que ignore si un proceso no estaba corriendo al momento del cierre.

---

## 5. Suite de Tests Unitarios (CSpec) y Reglas de Generación

Para garantizar la estabilidad y correctitud de cada módulo, se implementó una suite completa de pruebas unitarias utilizando el framework **CSpec**, siguiendo los estándares de diseño y generación del TP anterior.

> [!NOTE]
> La guía técnica completa con el detalle exhaustivo de cada test y patrones de mocking se encuentra en [`DOCUMENTACION_TESTS.md`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/_documentacion/DOCUMENTACION_TESTS.md).

### 5.1 Reglas de Diseño y Generación (TP Anterior)
1. **Mapeo 1:1 de archivos**: Para cada archivo `src/<archivo>.c` existe un archivo `tests/test_<archivo>.c` (a excepción de `main.c` que contiene el punto de entrada ejecutable).
2. **Compatibilidad IntelliSense**: Todos los archivos de prueba incorporan macros de preprocesador `#ifdef __INTELLISENSE__` para evitar falsos positivos de sintaxis en el editor.
3. **Aislamiento y Autolimpieza**: Cada contexto CSpec define bloques `before` y `after` que reservan y liberan recursos, garantizando que los tests sean independientes del orden de ejecución.
4. **Mocking sin sockets de red reales**: Se utiliza `socketpair(AF_UNIX, SOCK_STREAM, 0, sv)` para probar la serialización, deserialización y atención de peticiones de red en memoria.

### 5.2 Estructura de la Suite (27 Archivos / 88 Tests)
* **`utils` (15 tests)**: Handshake, configuración, loggers, protocolo binario, buffers y sockets.
* **`core` (31 tests)**: Registros de CPU, conjunto de instrucciones (SET, SUM, SUB, JNZ, NOOP, EXIT), MMU, ciclo de instrucción e interrupciones.
* **`placa` (16 tests)**: Marcos físicos de RAM, tablas de páginas de Jobs, archivo de offload (swap), métricas de consola y peticiones de memoria.
* **`planificador` (17 tests)**: PCBs, transiciones de estados, algoritmos de planificación (FIFO, RR, HRRN con fórmula $1 + \frac{W}{S}$), temporizador de quantum e hilo interruptor.
* **`storage` (9 tests)**: Filesystem FAT32, formateo de superbloque, checkpoints multi-bloque, transacciones y crash recovery del Journal.

### 5.3 Comandos de Ejecución
* Ejecución global:
  ```bash
  make test-unitarios
  ```
* Ejecución individual por módulo:
  ```bash
  make -C <modulo> test
  ```

---

## 6. Auditoría de Memoria con Valgrind y Correcciones de Concurrencia

### 6.1 Auditoría Valgrind y Eliminación de Fugas de Memoria
Se ejecutó un análisis exhaustivo con Valgrind (`valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=1`) sobre las suites de pruebas de los 5 módulos:

1. **Destrucción Profunda de PCBs (`destruir_pcb`)**:
   - **Causa**: La estructura `t_pcb` contiene punteros anidados a `t_registroDeTiempo` (con hasta 5 temporizadores `t_temporal*`), `t_inf_planificacion` y `t_cantidadesDeInteres`. Al liberar PCBs en tests o transiciones sin destructor específico, se generaban 12 bloques perdidos (720 bytes directos, 1.276 indirectos).
   - **Solución**: Se implementó [`destruir_pcb()`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.c#L136-L153) en [`proceso.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.h) y [`proceso.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.c), liberando cada temporizador activo y sus estructuras secundarias.
2. **Liberación de Buffers de Paquetes Salientes**:
   - **Causa**: En [`planificador_proceso_inicial.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_proceso_inicial.c#L13-L18) y [`planificador_server.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_server.c#L73-L81), se creaban buffers con `buffer_create()` y se enviaban con `enviar_paquete()`. Dado que `enviar_paquete()` no destruye el payload suministrado por el emisor, los buffers quedaban huérfanos en memoria.
   - **Solución**: Se agregaron las llamadas explícitas a `buffer_destroy(buffer)` posteriores al envío.
3. **Resultado Final**:
   - **0 bytes in use at exit, 0 blocks leaked, 0 errors** en los 5 módulos del sistema.

### 6.2 Prevención de Deadlocks y Fugas de Semáforos en el Planificador
- **Archivo afectado**: [`planificador/src/planificador_sched.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_sched.c#L34-L52).
- **Problema**: En `hilo_corto_plazo`, tras haber consumido un permiso de `sem_cores_libres`, si `obtener_core_libre()` retornaba `-1`, se ejecutaba `continue;` manteniendo bloqueado el mutex `m_ready`. Esto provocaba un auto-deadlock en la siguiente iteración y una pérdida irrecuperable de tokens del semáforo.
- **Solución**: Se insertó `sem_post(&ctx->sem_cores_libres); pthread_mutex_unlock(&ctx->m_ready);` antes del salto de iteración, y se restauró el estado del Core y el permiso en caso de que `pcb == NULL`.

### 6.3 Sincronización del Canal de Comunicación Planificador $\leftrightarrow$ Placa
- **Archivos afectados**: [`planificador/src/planificador_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_handlers.c), [`planificador/src/planificador_server.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_server.c), [`planificador/src/proceso.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/proceso.c).
- **Problema**: 
  1. `FINALIZAR_JOB`, `CREAR_JOB` y `PATH_CODIGO` se emitían sobre `ctx->socket_placa` sin adquirir el mutex `m_placa_sync`.
  2. Un hilo de escucha continua (`hilo_escuchar_placa`) ejecutaba `recibir_operacion(ctx->socket_placa)` concurrentemente con los hilos de atención de Cores que realizaban solicitudes síncronas (`ALLOC`, `FREE`, servicios). Esto producía robo e intercalado de paquetes TCP entre hilos.
  3. `next_jid++` se incrementaba sin exclusión mutua ante múltiples conexiones simultáneas de `INIT_JOB`.
- **Solución**:
  1. Se protegieron todos los envíos a Placa bajo `pthread_mutex_lock(&ctx->m_placa_sync)`.
  2. Se desacopló la atención de Page Faults: `manejar_page_fault` lanza un hilo de trabajo [`hilo_resolver_page_fault`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_handlers.c#L140-L177) que ejecuta la transacción solicitud-respuesta atómicamente bajo `m_placa_sync`, eliminando contenciones en el descriptor de socket y liberando de inmediato al Core.
  3. Se protegió `next_jid++` con el mutex `m_new`.

### 6.4 Exclusión Mutua en el Subsistema de Memoria de Placa
- **Archivos afectados**: [`placa/src/placa_utils.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_utils.h#L55-L57), [`placa/src/placa_init.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_init.c#L69-L71), [`placa/src/placa_offload.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_offload.c#L60-L80), [`placa/src/placa_paginacion.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.c), [`placa/src/placa_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c).
- **Problema**: Múltiples Cores concurrentes accedían sin sincronización al archivo de offload (corrompiendo la posición del puntero de archivo con `fseek`), a las tablas de páginas y marcos libres, y a la memoria principal (`memoria_principal`) durante lecturas, escrituras y reemplazos de marcos.
- **Solución**:
  - `m_offload_file`: Protege atómicamente las operaciones de `fseek` + `fread`/`fwrite` sobre el archivo de swap.
  - `m_paginacion`: Protege las tablas de páginas, bitmap de marcos, diccionario de instrucciones y algoritmos de selección de víctimas (Clock-M / LRU).
  - `m_memoria_ram`: Protege la memoria física contra lecturas/escrituras concurrentes con operaciones de swap.

### 6.5 Sincronización en Transacciones de Storage
- **Archivo afectado**: [`storage/src/journal.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/journal.c#L49-L59).
- **Problema**: La función `obtener_siguiente_id` incrementaba `journal->proximo_id` sin exclusión mutua, permitiendo que peticiones concurrentes recibieran el mismo número identificador de transacción en el Journal.
- **Solución**: Se sincronizó el incremento de `proximo_id` dentro del mutex `journal->mutex`.


