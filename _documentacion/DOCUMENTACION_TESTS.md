# Documentación de la Suite de Tests Unitarios (CSpec)

Esta guía documenta en detalle la arquitectura, reglas de generación, mecanismos internos, convenciones y ejecución de la suite de pruebas unitarias implementada con **CSpec** para el proyecto **EntrenadOS** (`tp-2026-2c-el-anteultimo-paradigma`).

---

## 1. Principios y Reglas de Generación (Heredadas del TP Anterior)

La suite de tests unitarios fue construida replicando exactamente las normas de diseño y buenas prácticas del TP de referencia (`TP-Cursada-SistemasOperativos-ElUltimoParadigma`):

### 1.1 Mapeo 1:1 entre Archivo Fuente y Archivo de Test
* Para **cada archivo `.c` de código fuente** ubicado en `src/` de cada módulo, existe un archivo homónimo `test_<archivo>.c` dentro del directorio `tests/` del módulo.
* **Excepción controlada**: El archivo `main.c` de cada módulo no se testea de forma unitaria porque representa el punto de entrada ejecutable del proceso productivo. Su compilación se excluye automáticamente de los tests mediante la variable `TEST_EXCLUDE = src/main.c` en `settings.mk`.
* En total, el proyecto cuenta con **27 archivos de código fuente** y exactamente **27 archivos de prueba unitaria**, totalizando **138 casos de prueba unitarios** con 100% de éxito.

### 1.2 Compatibilidad con VS Code e IntelliSense
La librería CSpec define macros como `context`, `describe`, `before`, `after`, `it` y `end` que pueden provocar falsas advertencias de sintaxis o subrayados rojos en VS Code. Para garantizar una experiencia de desarrollo limpia, **todos los archivos de test** inician con la siguiente guarda:

```c
#ifdef __INTELLISENSE__
    #undef context
    #define context(name) void cspec_context_##name()
    #undef describe
    #define describe(desc) 
    #undef before
    #define before 
    #undef after
    #define after 
    #undef it
    #define it(desc) 
    #undef end
    #define end 
#endif
```

### 1.3 Aislamiento, Fixtures y Limpieza Automática
* Cada bloque de prueba debe ser **independiente del orden de ejecución**.
* Se utiliza el bloque `before { ... } end` para inicializar el estado requerido (estructuras, contextos, sockets en memoria).
* Se utiliza el bloque `after { ... } end` para liberar memoria (`free`), destruir estructuras de las Commons (`list_destroy`, `queue_destroy`, `dictionary_destroy`), cerrar descriptores (`close`) y remover archivos temporales (`remove("/tmp/...")`).

---

## 2. Funcionamiento Interno de CSpec

### 2.1 El Mecanismo de Constructor y Registro Automático
* La macro `context(nombre_contexto)` se expande internamente a una función de C con el atributo de compilador `__attribute__((constructor))`:
  ```c
  void __attribute__((constructor)) cspec_context_##name()
  ```
* En C / GCC, las funciones marcadas con `__attribute__((constructor))` se ejecutan **automáticamente al cargarse el binario en memoria**, antes de que comience a ejecutarse `main()`.
* La librería compartida `libcspecs.so` ya implementa su propia función `int main(void)` que ejecuta `report(SPEC)`.
* **Regla crítica**: Ningún archivo de prueba debe definir una función `main()`. La vinculación con `-lcspecs` provee el punto de entrada que ejecuta todos los contextos registrados.

### 2.2 Convenciones de Macros y Aserciones
* **Booleanos**: CSpec define internamente `truthy` y `falsey`.
  - Correcto: `should_bool(condicion) be truthy;` o `should_bool(condicion) be falsey;`
  - Incorrecto: `should_bool(condicion) be true;` (provoca error de sintaxis en la macro).
* **Enteros y Punteros**:
  - `should_int(valor) be equal to(esperado);`
  - `should_ptr(puntero) not be null;` / `should_ptr(puntero) be null;`
* **Cadenas y Buffers de Tamaño Fijo**:
  - Para cadenas terminadas en `\0`, usar `should_string(str) be equal to("esperado");`.
  - **Precaución**: `should_string` invoca internamente `strcmp()`. Si se valida un campo de longitud fija que no tiene byte nulo terminador (por ejemplo `char firma[11]` en la cabecera del Superbloque FAT), `strcmp` causará una violación de segmento (*Segmentation Fault*). En esos casos, se debe utilizar `memcmp` y validar el resultado con `should_int`:
    ```c
    should_int(memcmp(sb.firma, "FAT32_TRAIN", 11)) be equal to(0);
    ```

---

## 3. Patrones de Mocking y Buenas Prácticas en Sistemas Operativos

### 3.1 Mocking de Sockets con `socketpair()`
Para probar funciones que envían o reciben paquetes binarios por red sin depender de un servidor externo ni ocupar puertos TCP del sistema operativo, se emplea `socketpair`:
```c
int sv[2];
socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
// sv[0] se asigna al módulo que se testea
// sv[1] actúa como el peer simulado (se escriben respuestas o se leen pedidos)
```
Ventajas:
1. Bidireccional y en memoria del kernel.
2. Inmune a colisiones de puertos o retrasos de red.
3. Permite cerrar un extremo (`close(sv[1])`) para testear el comportamiento ante caídas de conexión o errores de desconexión.

### 3.2 Manejo de Señales (`SIGPIPE`)
Cuando un test simula el cierre inesperado de un socket y el módulo intenta realizar un `write()` o `send()`, el kernel de Linux emite la señal `SIGPIPE`, la cual por defecto termina el proceso de prueba de forma abrupta.
Para evitar abortos en tests de desconexión:
```c
signal(SIGPIPE, SIG_IGN);
```

### 3.3 Simetría del Protocolo de Red
Las funciones de envío serializado (`enviar_paquete`) empaquetan en el stream tanto el `op_code` como el tamaño y el buffer. Al simular respuestas en los tests, se debe garantizar la simetría exacta de serialización; enviar un código de operación adicional desfasará los bytes esperados por `recibir_buffer()`, causando bloqueos indefinidos o deserializaciones erróneas.

---

## 4. Estructura y Cobertura de Módulos (27 Archivos / 138 Tests)

### 4.1 Módulo `utils` (`utils/tests/` - 22 Tests)
Pruebas de la librería estática compartida entre todos los módulos:
* [`test_hello.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/tests/test_hello.c) (5 tests):
  - Carga y lectura de archivos de configuración (`iniciar_config`).
  - Creación de logs en disco (`iniciar_logger`).
  - Handshake de bienvenida (`realizar_handshake`) y respuestas de confirmación.
  - Comportamiento ante desconexión abrupta del par (`HANDSHAKE_ERROR`).
* [`test_protocolo.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/tests/test_protocolo.c) (10 tests):
  - Creación y liberación de buffers de memoria (`crear_buffer`, `destruir_buffer`).
  - Serialización y deserialización de enteros `int` y `uint32_t`.
  - Serialización y deserialización de strings comunes y cadenas vacías.
  - Empaquetado y desempaquetado de secuencias binarias arbitrarias de bytes (streams).
  - Serialización completa del contexto de ejecución (`t_contexto_ejecucion`).
  - Tolerancia de punteros NULL en `buffer_destroy` y `buffer_reader_destroy`.
  - Casos límite en `buffer_add`: payload NULL o tamaños menores o iguales a 0.
  - Serialización y lectura secuencial de múltiples contextos de ejecución.
  - Serialización de strings extensos (1024 bytes) con caracteres especiales.
* [`test_sockets.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/utils/tests/test_sockets.c) (7 tests):
  - Validación de descriptores válidos e inválidos con `esConexionExitosa`.
  - Transmisión de códigos de operación con `enviar_codigo` y `recibir_operacion`.
  - Transmisión de buffers y lectura con `enviar_paquete` y `recibir_buffer`.
  - Manejo de buffers vacíos (size 0) sin bloqueos.
  - Detección de socket cerrado en `recibir_operacion` retornando -1.
  - Liberación segura de descriptores (`liberarSocket` con sockets válidos y con `-1`).
  - Comportamiento de `recibir_buffer` ante socket cerrado retornando buffer seguro.
  - Retorno de descriptor negativo al intentar conectar a IP o puerto inalcanzable.

### 4.2 Módulo `core` (`core/tests/` - 48 Tests)
Pruebas de la CPU virtual y el ciclo de instrucción:
* [`test_registros.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/tests/test_registros.c) (9 tests):
  - Lectura y escritura de registros generales de 4 bytes (`AX`, `BX`, `CX`, `DX`).
  - Lectura y escritura de registros especiales (`PC`, `P0-P5`, `E1-E3`).
  - Casos límite de overflow numérico (`0` y `UINT32_MAX`).
  - Registro inexistente retornando 0 de forma segura.
  - Validación de nombres con `es_registro` y descarte de constantes.
  - Tamaño de registros (4 bytes para válidos, 0 para inválidos).
  - Resolución unificada de registros e inmediatos con `obtener_valor_parametro` (incluyendo parámetro NULL).
  - Insensibilidad a mayúsculas/minúsculas ("ax", "pc", etc.).
  - Sobreescritura secuencial y persistencia en memoria.
* [`test_instrucciones.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/tests/test_instrucciones.c) (12 tests):
  - Búsqueda en el diccionario de instrucciones insensible a mayúsculas/minúsculas.
  - Instrucción `SET`: asignación de inmediatos y copia entre registros.
  - Instrucción `SUM`: suma algebraica con resultado en registro destino.
  - Instrucción `SUB`: resta algebraica con resultado en registro destino.
  - Instrucción `JNZ`: salto condicional si registro != 0.
  - Instrucción `JNZ`: no realiza salto si registro == 0.
  - Instrucción `NOOP`: avance del ciclo sin alteración de registros (con y sin parámetro de repetición).
  - Instrucción `EXIT`: emisión de la señal de desalojo por fin de proceso.
  - Casos límites de overflow y underflow de 32 bits en `SUM` y `SUB` (wrap-around módulo $2^{32}$).
  - Instrucción `JNZ` con registros como parámetro de destino de salto.
  - Instrucción `FORWARD`: ejecución neuronal completa, actualización de registros `E1`, `E2`, `E3` y acumulador.
  - Instrucción `FORWARD`: propagación de desalojo por Page Fault ante fallo en memoria.
* [`test_mmu.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/tests/test_mmu.c) (7 tests):
  - Traducción de dirección lógica a dirección física (`marco * tam_pag + offset`).
  - Detección de Page Fault actualizando `pagina_fault` en el contexto.
  - Partición de operaciones que atraviesan límites de páginas (`traducir_rango_logico`).
  - Partición multi-página abortando y liberando memoria ante Page Fault en página intermedia.
  - Lectura de memoria física (`mmu_leer_memoria`) con intercambio de paquetes con Placa.
  - Detección de Page Fault en `mmu_leer_memoria` retornando -1.
  - Escritura de memoria física (`mmu_escribir_memoria`) validando streams enviados a Placa.
* [`test_ciclo_instruccion.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/tests/test_ciclo_instruccion.c) (8 tests):
  - Etapa *Decode*: parseo de mnemónicos y cantidades variables de parámetros.
  - Etapa *Execute*: despacho a instrucciones válidas y desalojo forzado ante desconocidas.
  - Detección no bloqueante de interrupciones (`chequear_interrupciones`) sin mensajes.
  - Detección de `FIN_QUANTUM` pendiente mediante `recv(..., MSG_PEEK | MSG_DONTWAIT)`.
  - Etapa *Fetch*: solicitud de instrucción a Placa y recepción del string.
  - Manejo de error en etapa *Fetch* retornando NULL.
  - Detección de desconexión del Planificador retornando -1.
  - Ejecución completa del ciclo (`ejecutar_ciclo_de_instruccion`) con secuencia `SET` y `EXIT` enviando `FIN_PROCESO` y deslockeos a Placa.
* [`test_syscalls.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/tests/test_syscalls.c) (8 tests):
  - `syscall_alloc`: asignación exitosa y retorno de dirección base.
  - `syscall_alloc`: desalojo del proceso cuando Placa rechaza la asignación por memoria insuficiente.
  - `syscall_free`: envío de orden de liberación de páginas al Planificador.
  - `syscall_delete_checkpoint`: desalojo y propagación del nombre de archivo.
  - `syscall_init_job`: comunicación de creación de proceso y retorno sin bloqueo.
  - `syscall_load_batch`: traducción de rango lógico y desalojo bloqueante.
  - `syscall_load_batch`: detección y desalojo por Page Fault.
  - `syscall_save_checkpoint` y `syscall_report`: traducción y desalojo con parámetros.
* [`test_core_client.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/tests/test_core_client.c) (1 test):
  - Bucle de atención del cliente del Core y desconexión limpia ante socket cerrado.
* [`test_core_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/tests/test_core_handlers.c) (2 tests):
  - Recepción de mensajes genéricos.
  - Deserialización de proceso y despacho a ejecución.
* [`test_core_init.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/tests/test_core_init.c) (1 test):
  - Inicialización y validación del entorno de configuración de Core.

### 4.3 Módulo `placa` (`placa/tests/` - 25 Tests)
Pruebas del administrador de memoria física y swap offload:
* [`test_placa_paginacion.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/tests/test_placa_paginacion.c) (10 tests):
  - Creación de estructuras de proceso (`crear_job_en_memoria`).
  - Asignación dinámica de páginas en offload y retorno de dirección lógica contigua.
  - Resolución de fallos de página y asignación de marcos físicos de RAM.
  - Desbloqueo y limpieza del bit de lockeo tras operaciones de I/O (`deslockear_paginas`).
  - Finalización de proceso y liberación completa de marcos y estructuras en memoria.
  - Algoritmo de reemplazo **LRU**: selección de la página con menor timestamp ignorando páginas lockeadas.
  - Algoritmo de reemplazo **CLOCK-M**: inspección circular de bits de uso y modificado (prioridad a `(0,0)` y avance de puntero).
  - Swapping y reemplazo con **RAM llena**: desalojo de página víctima a offload y carga de nueva página en marco liberado.
  - Manejo de casos límites en `asignar_espacio`: PID inexistente y Offload saturado (retornando -1).
  - Manejo de casos límites en `liberar_espacio`: tolerancia de PIDs o direcciones inexistentes.
* [`test_placa_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/tests/test_placa_handlers.c) (7 tests):
  - Solicitud del tamaño de página (`PEDIR_TAM_PAGINA`).
  - Procesamiento de pedidos de asignación y liberación dinámica de memoria.
  - Lectura y escritura directa en direcciones físicas de RAM simulada.
  - Lectura de instrucciones (`procesar_leer_instruccion`) y retorno seguro de `"EXIT"` ante PC fuera de límite.
  - Consulta de marcos (`procesar_pedir_marco`) retornando marco si está presente o `-1` ante fallo de página.
  - Resolución de fallo de página (`procesar_resolver_page_fault`) y confirmación al Planificador.
  - Rechazo de asignación de espacio ante memoria insuficiente respondiendo `HANDSHAKE_FALLIDO`.
* [`test_placa_offload.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/tests/test_placa_offload.c) (3 tests):
  - Inicialización del archivo de swap binario con el tamaño exacto configurado.
  - Escritura y lectura de bloques en disco preservando el contenido íntegro.
  - Acceso a bloques extremos (bloque `0` y último bloque del archivo).
* [`test_placa_init.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/tests/test_placa_init.c) (1 test):
  - Carga de archivo de configuración y verificación de bitmaps y memoria contigua.
* [`test_placa_consola.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/tests/test_placa_consola.c) (2 tests):
  - Cálculo y reporte de marcos libres y ocupados en memoria RAM.
  - Cálculo y reporte de bloques libres y ocupados en el archivo de offload.
* [`test_placa_server.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/tests/test_placa_server.c) (2 tests):
  - Apertura de socket servidor en puerto disponible.
  - Manejo adecuado de error al intentar enlazar en puertos privilegiados sin permisos de superusuario.

### 4.4 Módulo `planificador` (`planificador/tests/` - 28 Tests)
Pruebas del Kernel de planificación de procesos y corto plazo:
* [`test_proceso.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_proceso.c) (8 tests):
  - Inicialización limpia de contextos de ejecución (`PC=0`, registros en 0).
  - Creación de PCB en estado `NEW` con identificadores y métricas temporales.
  - Búsqueda y remoción segura de PCB dentro de colas y listas sincronizadas.
  - Detección del primer core libre disponible en el multiprocesador.
  - Destrucción segura de PCB (`destruir_pcb`) con tolerancia a punteros nulos.
  - Actualización de contadores de syscalls y memoria dinámica (`incrementar_syscall`, `incrementar_alloc`).
  - Remoción en colas vacías, al inicio y al final de la lista.
  - Ingreso de proceso al sistema (`ingresar_proceso_al_sistema`) con notificación a Placa y semáforo `sem_new_jobs`.
* [`test_planificador_sched.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_planificador_sched.c) (8 tests):
  - Mapeo de cadenas de configuración (`"FIFO"`, `"RR"`, `"HRRN"`) a constantes enum.
  - Comportamiento de cola vacía (retorno `NULL`).
  - Despacho FIFO por estricto orden de llegada.
  - Despacho HRRN seleccionando el mayor *Response Ratio* ($1 + \frac{W}{S}$) entre múltiples procesos listos.
  - Cálculo de la estimación de ráfaga con alisado exponencial: $S_{n+1} = \alpha \cdot R_n + (1 - \alpha) \cdot S_n$.
  - Casos límites de estimación: $\alpha = 0.0$ (mantiene estimación previa) y $\alpha = 1.0$ (toma ráfaga real).
  - Encolado en READY (`encolar_en_ready`) con inicialización de temporizadores y métricas de transición.
  - Reporte e impresión de estadísticas de job (`imprimir_estadisticas_job`).
* [`test_planificador_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_planificador_handlers.c) (6 tests):
  - Manejo de fin de quantum: reencolado a `READY` y liberación del Core.
  - Manejo de finalización de proceso: transición a `EXIT` y notificación a Placa para desasignar recursos.
  - Syscall ALLOC: delegación síncrona a Placa y respuesta de dirección lógica a Core.
  - Syscall ALLOC con rechazo en Placa: respuesta de `HANDSHAKE_FALLIDO` a Core.
  - Syscall FREE: delegación síncrona a Placa y confirmación a Core.
  - Manejo de Page Fault: desalojo a `BLOCKED`, liberación de core, despacho de resolución y reencolado a `READY`.
* [`test_planificador_syscalls.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_planificador_syscalls.c) (2 tests):
  - Hilo de temporizador de quantum: emisión de interrupción si el proceso continúa ejecutando.
  - Supresión de interrupción si el proceso desalojó el core antes del vencimiento del quantum.
* [`test_planificador_proceso_inicial.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_planificador_proceso_inicial.c) (1 test):
  - Serialización y despacho del paquete `ATENDER_PROCESO` hacia el Core.
* [`test_planificador_init.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_planificador_init.c) (1 test):
  - Carga de archivo de configuración y verificación de semáforos, mutexes y colas.
* [`test_planificador_server.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/tests/test_planificador_server.c) (2 tests):
  - Creación del socket de escucha del planificador y manejo de puertos inválidos.

### 4.5 Módulo `storage` (`storage/tests/` - 15 Tests)
Pruebas del sistema de archivos FAT y recuperación por Journal:
* [`test_filesystem.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/tests/test_filesystem.c) (9 tests):
  - Formateo del filesystem: validación de superbloque, firma `"FAT32_TRAIN"` y tabla de asignación.
  - Guardado y lectura de checkpoint de bloque simple.
  - Guardado y lectura de checkpoint multi-bloque atravesando encadenamientos en la FAT.
  - Eliminación de archivos liberando sus entradas de directorio y cadenas de bloques FAT.
  - Consulta de archivos inexistentes retornando `false` de forma segura.
  - Eliminación de archivo inexistente retornando `false`.
  - Visualización con `filesystem_cat` de archivos válidos e inexistentes.
  - Sobreescritura de archivos existentes actualizando tamaño y bloques en FAT.
  - Saturación de espacio en disco: rechazo y reporte de `FILESYSTEM_ERROR_FAT` ante falta de bloques libres.
* [`test_journal.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/tests/test_journal.c) (5 tests):
  - Generación de identificadores de transacción monótonamente crecientes.
  - Ciclo de vida completo: registro de asiento, `COMMIT` y marcado `APPLIED`.
  - Recuperación tras caída (*Crash Recovery*): reproducción (*replay*) de transacciones comprometidas pendientes.
  - Tolerancia y validación ante parámetros `NULL` en funciones de journal.
  - Recuperación tras caída descartando transacciones incompletas que no alcanzaron `COMMIT`.
* [`test_storage_utils.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/tests/test_storage_utils.c) (1 test):
  - Inicialización completa del subsistema de storage desde archivo de configuración.

---

## 5. Instrucciones de Compilación y Ejecución


### 5.1 Ejecutar Todos los Tests Unitarios
Desde el directorio raíz del repositorio:
```bash
make test-unitarios
```
*(También se puede utilizar el alias `make test`)*.

El comando compilará los ejecutables de test de cada módulo si sufrieron modificaciones y los ejecutará en orden secuencial emitiendo el resumen de especificaciones de CSpec:
```text
==================================================
🎉 ¡Todos los tests unitarios pasaron con éxito! 
==================================================
```

### 5.2 Ejecutar Tests de un Módulo Individual
Para compilar y correr únicamente la suite de un módulo en particular:
```bash
make -C utils test
make -C core test
make -C placa test
make -C planificador test
make -C storage test
```

### 5.3 Limpieza de Binarios de Test
Para recompilar la suite desde cero limpiando los ejecutables en `bin/` y los objetos en `obj/`:
```bash
make clean
make test-unitarios
```
