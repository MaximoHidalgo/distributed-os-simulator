# Documentación de Correcciones y Ajustes del Sistema

Este documento describe en profundidad las correcciones y ajustes arquitectónicos realizados en el código fuente de los módulos y en los tests unitarios con motivo de la expansión de la suite de pruebas con **CSpec** y las auditorías de memoria con **Valgrind**.

Al diseñar pruebas de límites y casos extremos con sockets en memoria (`socketpair`), emergieron discrepancias sutiles en la simetría de los protocolos binarios y en la visibilidad de funciones que fueron corregidas para asegurar la robustez del sistema.

---

## 1. Correcciones de Simetría en el Protocolo de Red (`planificador/src/planificador_handlers.c`)

### 1.1 Contexto del Mecanismo de Sockets y Framing
En la arquitectura de **EntrenadOS**, la comunicación entre procesos utiliza dos funciones primitivas de envío sobre sockets TCP / Unix Domain Sockets:
1. `enviar_codigo(socket, op_code)`: Escribe 4 bytes con el código de operación.
2. `enviar_paquete(socket, op_code, buffer)`: Serializa en un único flujo continuo:
   - `[op_code (4 bytes)]`
   - `[buffer->size (4 bytes)]`
   - `[buffer->stream (buffer->size bytes)]`

En el lado receptor, la convención estándar de recepción es:
- Primero se recibe el código de operación: `op = recibir_operacion(socket);` (lee 4 bytes).
- Si dicho código incluye payload, se invoca `buf = recibir_buffer(socket);`, el cual lee primero el entero con el tamaño y luego los bytes del stream mediante `MSG_WAITALL`.

---

### 1.2 Problema A: Envío de Opcodes Consecutivos hacia el Core en `manejar_alloc` y `manejar_free`

#### Diagnóstico
En [planificador/src/planificador_handlers.c](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_handlers.c#L391), al responder al Core tras un pedido de reserva de memoria (`ALLOC`), se ejecutaba:

```c
// Código defectuoso anterior:
enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
t_buffer* buf_resp_core = buffer_create();
buffer_add_int(buf_resp_core, dir_logica);
enviar_paquete(socket_cliente, ASIGNAR_ESPACIO, buf_resp_core); 
buffer_destroy(buf_resp_core);
```

#### Flujo de Bytes en el Socket
El flujo transmitido hacia el Core quedaba estructurado de la siguiente forma:

```text
+---------------------+-------------------+-----------------+-----------------------+
|  HANDSHAKE_EXITOSO  |  ASIGNAR_ESPACIO  |  size (4 bytes) |  dir_logica (4 bytes) |
+---------------------+-------------------+-----------------+-----------------------+
        4B                    4B                  4B                   4B
```

#### Impacto en el Core ([core/src/syscalls.c](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/core/src/syscalls.c#L21-L25))
El Core procesa la respuesta de `ALLOC` con la siguiente secuencia:
```c
int op_code = recibir_operacion(ctx->socket_planificador); // Consume HANDSHAKE_EXITOSO (4B)
if (op_code == HANDSHAKE_EXITOSO) { 
    t_buffer* resp = recibir_buffer(ctx->socket_planificador); // Llama a recv(..., &size, 4B)
```
Al invocar `recibir_buffer()`, la función espera leer los 4 bytes del **tamaño del payload** (`size`). Sin embargo, en el socket el siguiente valor era el código `ASIGNAR_ESPACIO` (ej. valor numérico `10`).

Como consecuencia, `recibir_buffer()` interpretaba el entero `10` como `size = 10` e intentaba leer 10 bytes con `MSG_WAITALL`, desfasando todos los mensajes posteriores o bloqueando el hilo de ejecución indefinidamente.

#### Solución Implementada
Se eliminó la llamada redundante a `enviar_codigo()` y se unificó la transmisión mediante un único paquete con el código esperado por el Core:

```diff
-        enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
         t_buffer* buf_resp_core = buffer_create();
         buffer_add_int(buf_resp_core, dir_logica);
-        enviar_paquete(socket_cliente, ASIGNAR_ESPACIO, buf_resp_core); 
+        enviar_paquete(socket_cliente, HANDSHAKE_EXITOSO, buf_resp_core); 
         buffer_destroy(buf_resp_core);
```

Exactamente la misma corrección se aplicó a `manejar_free`:
```diff
-        enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
         t_buffer* buf_resp_core = buffer_create();
-        enviar_paquete(socket_cliente, LIBERAR_ESPACIO, buf_resp_core);
+        enviar_paquete(socket_cliente, HANDSHAKE_EXITOSO, buf_resp_core);
         buffer_destroy(buf_resp_core);
```

---

### 1.3 Problema B: Desfasaje de Lectura de la Respuesta de Placa en `manejar_alloc`

#### Diagnóstico
En [placa/src/placa_handlers.c](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c#L238-L244), cuando la asignación de espacio es exitosa, Placa envía:
```c
enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
t_buffer* resp_buf = buffer_create();
buffer_add_int(resp_buf, res); 
enviar_paquete(socket_cliente, ASIGNAR_ESPACIO, resp_buf);
buffer_destroy(resp_buf);
```

El Planificador leía el primer código con:
```c
int op_placa = recibir_operacion(ctx->socket_placa);
if (op_placa == HANDSHAKE_EXITOSO) { 
    t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
```
Nuevamente, el Planificador no consumía el código `ASIGNAR_ESPACIO` antes de llamar a `recibir_buffer()`, provocando que `recibir_buffer()` leyera `ASIGNAR_ESPACIO` como tamaño de buffer.

#### Solución Implementada
Se agregó la lectura del código de operación del paquete enviado por Placa:
```diff
     int op_placa = recibir_operacion(ctx->socket_placa);
     if (op_placa == HANDSHAKE_EXITOSO) { 
+        (void)recibir_operacion(ctx->socket_placa); // Consumir opcode ASIGNAR_ESPACIO enviado por Placa
         t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
```

---

### 1.4 Problema C: Intentos de Lectura de Buffers en Respuestas Sin Payload

#### Diagnóstico
1. **En caso de memoria insuficiente en Placa**:
   En [placa/src/placa_handlers.c](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c#L245-L247):
   ```c
   } else {
       enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
   }
   ```
   Placa únicamente transmite el código `HANDSHAKE_FALLIDO`. No envía ningún payload ni buffer adjunto. Sin embargo, en el bloque `else` de `manejar_alloc`, el Planificador contenía:
   ```c
   } else {
       t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa); // ¡Intento de leer buffer inexistente!
       buffer_destroy(buf_resp_placa); 
       pthread_mutex_unlock(&ctx->m_placa_sync);
       enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
   }
   ```
2. **En la liberación de espacio (`manejar_free`)**:
   Placa ejecuta [procesar_liberar_espacio](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_handlers.c#L253-L265) y finaliza con:
   ```c
   enviar_codigo(socket_cliente, HANDSHAKE_EXITOSO);
   ```
   No transmite ningún buffer. El Planificador llamaba erróneamente a `recibir_buffer(ctx->socket_placa)`.

#### Solución Implementada
Se eliminaron las llamadas espurias a `recibir_buffer()` en las ramas donde el protocolo no define el envío de datos:

```diff
     } else {
-        t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
-        buffer_destroy(buf_resp_placa); 
         pthread_mutex_unlock(&ctx->m_placa_sync);
         enviar_codigo(socket_cliente, HANDSHAKE_FALLIDO);
     }
```

```diff
     (void)recibir_operacion(ctx->socket_placa);
-    t_buffer* buf_resp_placa = recibir_buffer(ctx->socket_placa);
-    buffer_destroy(buf_resp_placa);
     pthread_mutex_unlock(&ctx->m_placa_sync);
```

---

## 2. Exposición de Algoritmo de Reemplazo (`placa/src/placa_paginacion.h`)

### 2.1 Contexto y Diagnóstico
En [placa/src/placa_paginacion.c](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.c#L248), la función encargada de seleccionar la página víctima según el algoritmo configurado es:

```c
t_pagina* elegir_victima_reemplazo(t_contexto_placa* ctx);
```

Esta función contenía visibilidad global (no estaba declarada como `static`), pero su prototipo no se encontraba declarado en [placa/src/placa_paginacion.h](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.h).

Para testear exhaustivamente los casos límite de reemplazo en [`placa/tests/test_placa_paginacion.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/tests/test_placa_paginacion.c#L125-L175):
1. **LRU**: Validar que ignore páginas que se encuentren bloqueadas en memoria (`lockeada = true`) debido a una operación de I/O en progreso.
2. **CLOCK-M**: Validar la secuencia de los 4 pasos teóricos (Uso=0, Mod=0 primero; luego Uso=0, Mod=1 reseteando Uso; etc.).

Sin el prototipo en el header, el test generaba advertencias de compilación `implicit declaration of function`.

### 2.2 Solución Implementada
Se agregó la declaración formal de la función en el encabezado público del módulo:

```diff
 void finalizar_job_en_memoria(t_contexto_placa* ctx, int pid);
 void deslockear_paginas(t_contexto_placa* ctx, int pid);
+t_pagina* elegir_victima_reemplazo(t_contexto_placa* ctx);
 
 #endif
```

---

## 3. Corrección de Fuga de Memoria en Fixture de Test (`placa/tests/test_placa_handlers.c`)

### 3.1 Detección con Valgrind
Durante la auditoría dinámica con Valgrind sobre `./bin/placa_tests`, se detectó una pérdida de memoria de 63 bytes en 5 bloques:

```text
==247421== 63 (16 direct, 47 indirect) bytes in 1 blocks are definitely lost in loss record 5 of 5
==247421==    at 0x485B858: malloc (vg_replace_malloc.c:447)
==247421==    by 0x488F340: list_create (list.c:37)
==247421==    by 0x4003F9C: __$__.4 (test_placa_handlers.c:179)
```

### 3.2 Causa Raíz
En el test unitario de `procesar_leer_instruccion`:
- Se creaba una lista (`t_list* instrs = list_create()`) con dos strings duplicados (`string_duplicate("SET BX 10")` y `string_duplicate("EXIT")`).
- La lista se insertaba en el diccionario `ctx.instrucciones_por_pid`.
- En el bloque `after { ... }` de limpieza del test, se invocaba:
  ```c
  dictionary_destroy(ctx.instrucciones_por_pid);
  ```
- **Comportamiento de las Commons**: `dictionary_destroy()` libera la tabla de hash interna del diccionario, pero **no libera los valores asociados** a las claves. Por lo tanto, tanto la lista como los strings contenidos dentro de ella quedaban huérfanos en el heap.

### 3.3 Solución Implementada
Se definió un destructor en cascada para la lista de instrucciones y se reemplazó la llamada por `dictionary_destroy_and_destroy_elements()`:

```c
static void destruir_lista_instrucciones(void* elem) {
    t_list* lista = (t_list*)elem;
    list_destroy_and_destroy_elements(lista, free);
}
```

```diff
         after {
             limpiar_paginacion(&ctx);
             limpiar_archivo_offload(&ctx);
-            dictionary_destroy(ctx.instrucciones_por_pid);
+            dictionary_destroy_and_destroy_elements(ctx.instrucciones_por_pid, (void*)destruir_lista_instrucciones);
             unlink("/tmp/test_phandlers_offload.bin");
```

Con este ajuste, la corrida de Valgrind en `placa_tests` pasó a registrar **0 bytes perdidos en 0 bloques**:
```text
All heap blocks were freed -- no leaks are possible
ERROR SUMMARY: 0 errors from 0 contexts
```

---

## 4. Resumen de Archivos Modificados

| Archivo | Tipo de Cambio | Justificación |
| :--- | :--- | :--- |
| [`planificador/src/planificador_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/planificador/src/planificador_handlers.c) | Corrección de protocolo | Evita envío de dobles opcodes a Core y lecturas de buffers inexistentes a Placa. Resuelve bloqueos en `recv()`. |
| [`placa/src/placa_paginacion.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/src/placa_paginacion.h) | Exposición de prototipo | Permite probar unitariamente `elegir_victima_reemplazo` con algoritmos `LRU` y `CLOCK-M`. |
| [`placa/tests/test_placa_handlers.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/placa/tests/test_placa_handlers.c) | Limpieza de fixtures | Destrucción recursiva de elementos del diccionario para eliminar memory leaks en Valgrind. |
