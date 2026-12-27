# Auditoría Integral y Correcciones Finales — EntrenadOS

## Resumen Ejecutivo

Se realizó una auditoría completa de los 5 módulos de **EntrenadOS** (`utils`, `core`, `placa`, `planificador` y `storage`) contrastando el código fuente real contra el enunciado oficial (`TP 2C2026 - EntrenadOS.pdf`) y el documento de pruebas finales (`2c2026 - EntrenadOS - Pruebas.pdf`). Se corrigieron defectos bloqueantes de especificación, condiciones de carrera, un *self-deadlock* en el planificador de corto plazo, métricas de memoria imprecisas, brechas de durabilidad en la recuperación del Journal y la totalidad de los logs obligatorios (`LOG_LEVEL_INFO`).

Tras aplicar las correcciones, el proyecto compila con **0 errores y 0 advertencias (`-Wall`)**, supera **144/144 tests unitarios (CSpec)** con **0 bytes filtrados y 0 errores de memoria en Valgrind**, y aprueba los **6 escenarios de pruebas finales** de extremo a extremo.

---

## 1. Hallazgos Bloqueantes Resueltos (P0)

### 1.1 Finalización de Jobs ante errores de Storage (`SAVE_CHECKPOINT` y `LOAD_CHECKPOINT`)
- **Archivos:** `planificador/src/planificador_syscalls.c` (`hilo_manejo_checkpoint`).
- **Problema:** Cuando Storage devolvía `CHECKPOINT_ERROR` (directorio lleno, falta de espacio en FAT o checkpoint inexistente), `hilo_manejo_checkpoint()` reencolaba el Job en `READY` en los tres casos. Esto violaba la consigna (pág. 28 del Enunciado y pág. 9 de Pruebas Finales):
  - `SAVE_CHECKPOINT` fallido → **debe finalizar el Job**.
  - `LOAD_CHECKPOINT` fallido → **debe finalizar el Job**.
  - `DELETE_CHECKPOINT` fallido → **debe loguear error y continuar** en `READY`.
- **Solución:** Se incorporó control determinista por operación dentro de `hilo_manejo_checkpoint()`. Ante fallo en `SAVE_CHECKPOINT` o `LOAD_CHECKPOINT`, el hilo deslockea las páginas en Placa, retira el PCB de `cola_blocked`, transiciona a `ESTADO_EXIT`, agrega a `cola_exit`, imprime estadísticas con motivo explícito (`ERROR_STORAGE_SAVE` / `ERROR_STORAGE_LOAD`), notifica `FINALIZAR_JOB` a Placa y libera `sem_multiprogramacion`. Ante fallo en `DELETE_CHECKPOINT`, únicamente registra el error y reencola en `READY`.
- **Por qué (trade-off):** Se eligió ejecutar el flujo de finalización directamente en el hilo de atención de la syscall (protegido por `m_blocked`, `m_exit` y `m_placa_sync`) en lugar de introducir una cola auxiliar de terminaciones diferidas. Esto evita un paso extra de sincronización y garantiza que los recursos en Placa y el grado de multiprogramación se liberen de inmediato.

### 1.2 *Self-deadlock* en `hilo_corto_plazo` ante cola `READY` vacía
- **Archivo:** `planificador/src/planificador_sched.c` (`hilo_corto_plazo`, líneas 33–37).
- **Problema:** Luego de esperar `sem_cores_libres` y volver a tomar `ctx->m_ready`, si `list_is_empty(ctx->cola_ready)` resultaba verdadero, el código ejecutaba `continue;` **sin liberar `ctx->m_ready`**. Al iniciar la iteración siguiente volvía a llamar `pthread_mutex_lock(&ctx->m_ready)`, provocando un bloqueo permanente del planificador de corto plazo.
- **Solución:** Se agregó `pthread_mutex_unlock(&ctx->m_ready)` antes de devolver el permiso del semáforo y hacer `continue`.

### 1.3 Validación defectuosa de configuración en Planificador
- **Archivo:** `planificador/src/planificador_init.c` (`validarConfig` y `crearLogger`).
- **Problema:** La condición combinaba todas las claves críticas con `&& (!config_has_property(config, "LOG_LEVEL"))`. Si `LOG_LEVEL` estaba presente, la falta de cualquier otra clave obligatoria (`IP_PLACA`, `HRRN_ALFA`, `PATH_DATOS`, etc.) pasaba inadvertida y producía `NULL` dereference más adelante. Adicionalmente, `crearLogger()` invocaba `log_destroy(logger)` cuando `logger == NULL`.
- **Solución:** Se reemplazó `&&` por `||` para exigir la presencia de todas las claves y se corrigió `crearLogger()` para terminar con `exit(EXIT_FAILURE)` si falla la creación del archivo de log.

### 1.4 Condición de carrera por orden de locks en accesos a RAM de Placa
- **Archivo:** `placa/src/placa_handlers.c` (`procesar_leer_memoria`, `procesar_escribir_memoria`).
- **Problema:** Ambos handlers tomaban únicamente `ctx->m_memoria_ram`, pero modificaban `ctx->paginas_en_ram[marco]` (`uso`, `modificado`, `tiempo_carga`) sin adquirir `ctx->m_paginacion`. Un reemplazo de página o `finalizar_job_en_memoria()` concurrente podía liberar o reasignar el descriptor `t_pagina*` bajo `m_paginacion`, generando *data race* o *use-after-free*.
- **Solución:** Se estandarizó la jerarquía global de locks en Placa: **`m_paginacion` → `m_memoria_ram`**, idéntica a la usada en `placa_paginacion.c`, eliminando tanto la condición de carrera como cualquier riesgo de *deadlock* por inversión de orden.

### 1.5 Condición de carrera en comandos `INFO` y `TLS` de la consola de Placa
- **Archivo:** `placa/src/placa_consola.c` (`hilo_consola_placa`).
- **Problema:** `INFO` y `TLS` recorrían `frames_libres`, `offload_libres`, `paginas_en_ram` y `tablas_paginas` sin adquirir `ctx->m_paginacion`, lo que podía leer estructuras a medio mutar o crashear durante la prueba de estabilidad.
- **Solución:** Se encapsularon las lecturas bajo `ctx->m_paginacion` (manteniendo los `printf` de `INFO` fuera de la sección crítica para no retener el lock durante I/O de terminal) y se agregó `string_trim` + `fflush(stdout)`.

### 1.6 Logs obligatorios faltantes o fuera de formato en los 4 módulos
La consigna establece (pág. 7) que la omisión de logs mínimos y obligatorios en `LOG_LEVEL_INFO` invalida la entrega. Se auditaron y normalizaron todos los mensajes contra las tablas oficiales (págs. 13, 19, 24 y 30):

| Módulo | Log obligatorio corregido / agregado | Archivo |
| :--- | :--- | :--- |
| **Planificador** | `## Módulo: CORE <ID>` | `planificador/src/planificador_core.c` |
| **Planificador** | `## (<JID>) - Desalojado por fin de quantum` (estaba comentado) | `planificador/src/planificador_handlers.c` |
| **Planificador** | `## (<JID>) - <Lectura/Escritura> - Dirección Física: <DF> - Tamaño: <TAM>` en `LOAD_BATCH`, `LABEL`, `REPORT`, `SAVE_CHECKPOINT` y `LOAD_CHECKPOINT` | `planificador/src/planificador_syscalls.c` |
| **Planificador** | `## (<JID>) finalizó <SERVICIO> y pasa a READY` (faltaban paréntesis en `LABEL` y formato unificado en checkpoints) | `planificador/src/planificador_syscalls.c` |
| **Core** | `## JID: <JID> - Acción: <Lectura/Escritura> - Dirección Física: <DF> - Tamaño: <TAM>` | `core/src/mmu.c` |
| **Core** | `## Conectado a <Planificador/Placa> exitosamente` + baja a `DEBUG` de logs duplicados de `Ejecutando:` | `core/src/core_init.c`, `instrucciones.c`, `syscalls.c` |
| **Placa** | `## Módulo: CORE <ID>` y `## Módulo: PLANIFICADOR` | `placa/src/placa_server.c` |
| **Placa** | `## JID: <JID> - Obtener instrucción: <PC> - Instrucción: <INSTR>` | `placa/src/placa_handlers.c` |
| **Placa** | `## JID: <JID> - <Lectura/Escritura> - Dir. Física: <DF> - Tamaño: <TAM>` | `placa/src/placa_handlers.c` |
| **Placa** | `## JID: <JID> - Subida a Memoria - Página: <PAG> - Marco: <MARCO>` | `placa/src/placa_paginacion.c` |
| **Placa** | `## JID: <JID> - Bajada al Offload - Página: <PAG>` | `placa/src/placa_paginacion.c` |
| **Placa** | `## Reemplazo - Marco: <MARCO> - JID Víctima: <JID> - Página Víctima: <PAG>` | `placa/src/placa_paginacion.c` |
| **Storage** | `## Módulo: PLANIFICADOR` | `storage/src/storage_utils.c` |
| **Storage** | `## ERROR - <Falta de espacio en FAT / Directorio lleno> al intentar guardar: <NOMBRE>` | `storage/src/storage_utils.c` |
| **Storage** | `## Eliminacion Checkpoint: <NOMBRE> - Tamaño: <TAM> completada` | `storage/src/storage_utils.c`, `filesystem.c` |
| **Storage** | `## Acceso FAT - Entrada: <ENTRADA> - Valor: 0x<VALOR>` | `storage/src/filesystem.c` |
| **Storage** | `## Acceso Bloque - Checkpoint: <NOMBRE> - Bloque: <BLOQUE>` | `storage/src/filesystem.c` |

---

## 2. Mejoras de Diseño, Concurrencia y Consistencia (P1)

### 2.1 Cálculo real del pico de memoria dinámica por Job (`tamanioMaxMemDinamica`)
- **Archivos:** `planificador/src/proceso.h`, `planificador/src/proceso.c`, `planificador/src/planificador_handlers.c`.
- **Problema:** La consigna exige reportar el *"Tamaño máximo de memoria dinámica ocupada en un momento dado"* (pág. 12). Anteriormente `incrementar_alloc()` acumulaba indefinidamente (`+= tamanio`) sin descontar al ejecutar `FREE`, sobreestimando la métrica en Jobs que reutilizan memoria.
- **Solución:** Se añadieron `tamanioActualMemDinamica` y un diccionario `asignaciones_activas` (`dir_logica -> int* tamanio`) dentro de `t_pcb`, gestionados mediante `registrar_alloc()` y `registrar_free()` y liberados en `destruir_pcb()`.
```c
// Ejemplo: ALLOC 128 -> ALLOC 256 (pico=384) -> FREE 256 (actual=128) -> ALLOC 64 (actual=192, pico=384)
pcb->tamanioActualMemDinamica += tamanio;
if (pcb->tamanioActualMemDinamica > pcb->tamanioMaxMemDinamica) {
    pcb->tamanioMaxMemDinamica = pcb->tamanioActualMemDinamica;
}
```
- **Trade-off:** Se conservó `incrementar_alloc()` como fachada compatible para no romper tests existentes, mientras `manejar_alloc()` y `manejar_free()` invocan `registrar_alloc()` / `registrar_free()`.

### 2.2 Sincronización de creación de Jobs (`CREAR_JOB` ACK)
- **Archivos:** `planificador/src/proceso.c`, `placa/src/placa_handlers.c`, `planificador/tests/test_proceso.c`.
- **Problema:** `CREAR_JOB` se enviaba de forma *fire-and-forget*. Cuando un Job ejecutaba `INIT_JOB` mientras había Cores libres, el Core podía despachar y pedir `LEER_INSTRUCCION` (PC 0) antes de que Placa terminara de abrir el `.asm` y registrar su tabla de páginas, haciendo que Placa devolviera `EXIT` prematuramente.
- **Solución:** `procesar_crear_job()` ahora envía `enviar_codigo(socket_cliente, CREAR_JOB)` al finalizar la carga de instrucciones y `crear_job_en_memoria()`, y `ingresar_proceso_al_sistema()` aguarda dicho ACK bajo `m_placa_sync` antes de encolar el PCB en `NEW` y señalizar `sem_new_jobs`.

### 2.3 Race condition en temporizador de ráfaga HRRN
- **Archivo:** `planificador/src/planificador_sched.c` (`hilo_corto_plazo`).
- **Problema:** `pcb->times->tiempo_en_ejecucion = temporal_create()` se ejecutaba *después* de `despachar_proceso_a_core()`. Si un Core devolvía el contexto muy rápido (por ejemplo, un `PAGE_FAULT` o `EXIT` inmediato), `actualizar_estimacion_rafaga()` encontraba `tiempo_en_ejecucion == NULL` y omitía el recálculo.
- **Solución:** Se movió la creación del temporizador antes de `despachar_proceso_a_core()`, con limpieza automática si el despacho falla por desconexión del Core.

### 2.4 Soporte de Cores con ID arbitrario y reconexión segura en Placa
- **Archivo:** `placa/src/placa_server.c` (`atender_cliente`).
- **Problema:** Planificador ya soportaba dinámicamente cualquier `core_id >= 0` en una lista enlazada, pero Placa rechazaba `core_id >= 10` por el tamaño fijo de `socket_cores[10]` y además limpiaba incondicionalmente `ctx->socket_cores[core_id] = -1` al desconectar (pudiendo pisar el socket de una reconexión reciente del mismo Core).
- **Solución:** Placa ahora acepta cualquier `core_id >= 0`, indexa `socket_cores` solo cuando `core_id < 10`, y al desconectar solo limpia la entrada si `ctx->socket_cores[core_id] == socket_cliente`.

### 2.5 Durabilidad WAL en recuperación de Journal (`fsync` tras replay)
- **Archivo:** `storage/src/filesystem.c` (`aplicar_op_write`, `aplicar_op_fat`, `aplicar_op_dir`).
- **Problema:** Durante `journal_recuperar()`, las operaciones re-aplicadas (`OP_WRITE`, `OP_FAT`, `OP_DIR`) escribían en `storage.dat` sin forzar `fsync(fs->fd)` antes de que `journal_applied()` persistiera la marca `RECORD_APPLIED` en `journal.log`. Un corte de energía inmediato podía dejar el asiento marcado como aplicado sin haber bajado a disco las páginas de caché del kernel.
- **Solución:** Se incorporó `fsync(fs->fd)` en las operaciones de replay para garantizar que los datos y metadatos estén en disco antes de escribir `RECORD_APPLIED`.

---

## 3. Robustez y Correcciones Menores (P2)

- **Inicialización determinista en Core:** `t_job_actual job = {0};` en `core/src/core_handlers.c` elimina basura de pila en `syscall_fisicas` y `syscall_param`.
- **Salida limpia ante fallo de Handshake en Core:** `core/src/core_init.c` ahora aborta con `exit(EXIT_FAILURE)` si `HANDSHAKE_FALLIDO`, en lugar de entrar al bucle de recepción con un socket rechazado.
- **Tolerancia a agotamiento de Offload sin matar Placa:** `buscar_o_crear_pagina()` en `placa/src/placa_paginacion.c` retorna `NULL` en lugar de llamar `exit(EXIT_FAILURE)`, evitando la caída completa del servidor Placa.
- **Consola de Storage tolerante a CRLF y pipes:** `strtok(..., " \t\r\n")`, `fflush(stdout)` tras cada comando y comillas seguras en `mkdir -p '%s'` en `storage/src/storage_utils.c`.
- **Resiliencia en servicios del Planificador:** `calloc(1, size_total > 0 ? size_total : 1)`, `fflush(stdout)` antes del `fgets()` del Labeler y validación de `op_placa == LEER_MEMORIA` antes de deserializar en `planificador/src/planificador_syscalls.c`.

---

## 4. Verificación: Compilación, Tests Unitarios, Valgrind y Pruebas Finales

### 4.1 Compilación y Suite Unitaria (CSpec + Valgrind)
Ejecutados sobre Ubuntu 24.04 (GCC + Valgrind 3.22.0):
- **Compilación (`make clean && make all`):** 0 errores, 0 advertencias con `-Wall`.
- **Tests unitarios (`make test-unitarios`):** **144/144 exitosos** (se añadieron 2 tests de regresión en `planificador/tests/test_proceso.c` y `planificador/tests/test_planificador_syscalls.c`):
  - `utils_tests`: 22/22 — Valgrind: `0 bytes in 0 blocks`, `0 errors`.
  - `core_tests`: 49/49 — Valgrind: `0 bytes in 0 blocks`, `0 errors`.
  - `placa_tests`: 25/25 — Valgrind: `0 bytes in 0 blocks`, `0 errors`.
  - `planificador_tests`: 33/33 — Valgrind: `0 bytes in 0 blocks`, `0 errors`.
  - `storage_tests`: 15/15 — Valgrind: `0 bytes in 0 blocks`, `0 errors`.
- **Higiene del repositorio:** Verificado con `git ls-files` que no existen binarios ni objetos compilados (`.o`, `.a`, `bin/`) trackeados ni IPs `127.0.0.1` hardcodeadas en `src/`.

### 4.2 Resultados de las 6 Pruebas Finales

| # | Escenario | Variante | Resultado | Evidencia verificada |
| :---: | :--- | :--- | :---: | :--- |
| 1 | `01_planificacion` | `FIFO`, `RR`, `HRRN` | **PASS** | 4/4 Jobs en `EXIT` en las 3 variantes; `reportes.log` con idénticos 6 valores (`02`, `06`, `04`, `0C`, `78`, `F0`); RR desaloja con log exacto; HRRN ejecuta 2ª ráfaga de Jobs cortos antes que `PLANI_LARGO`. |
| 2 | `02_memoria` | `LRU`, `CLOCK-M` | **PASS** | 3/3 Jobs en `EXIT`; salida de 256 bytes **idéntica bit a bit** entre ambos algoritmos (`LRU == CLOCK-M: True`); páginas limpias no se escriben al Offload (LRU: 32 reemplazos / 24 bajadas; CLOCK-M: 43 reemplazos / 35 bajadas). |
| 3 | `03_servicios` | Loader / Labeler / Logger | **PASS** | 4/4 Jobs en `EXIT`; `reportes.log` con etiquetas exactas `PERRO001`, `GATO0002`, `LORO0003` en orden FIFO; deslockeo únicamente al finalizar cada servicio. |
| 4 | `04_storage` | `checkpoints` y `fs_lleno` | **PASS** | Persistencia entre Jobs, log `Eliminacion Checkpoint: modelo_st - Tamaño: 128 completada`, continuidad ante `DELETE_CHECKPOINT` inexistente, finalización controlada (`ERROR_STORAGE_LOAD`/`ERROR_STORAGE_SAVE`) ante `LOAD` inexistente, directorio lleno (`ck_5`) y FAT llena (`ck_enorme`); `FS_C` reutiliza bloques y reporta `00 07 0E ... 69`; `LS` tras reinicio de Storage confirma persistencia. |
| 5 | `05_journal` | Corte A y Corte B | **PASS** | Corte A: asiento 2 `DESCARTADO`, `JOURNAL_VERIFICAR_A` lee `V1` intacto (256 B); Corte B: asiento 2 `APLICADO`, `JOURNAL_VERIFICAR_B` lee `V2` completo (512 B). Doble reinicio de Storage con `LS` y `CAT modelo 16` confirmado idempotente. |
| 6 | `06_estabilidad` | Dinámica de Cores + `INFO`/`TLS`/`LS` | **PASS** | **13/13 Jobs** en `EXIT` (531s), 12 líneas en `reportes.log`, **0 errores** en todos los módulos. Dinámica validada: `+Core 3`, `kill -9 Core 2` (reencolado limpio de PID 1 a `READY`), reconexión `Core 2` + `+Core 4`. Al cierre: Placa `INFO` reporta **0.00% RAM (0/64 frames, 0 lockeados)**, **0.00% Offload (0/128 bloques)**, **0 Jobs** (`TLS` vacío); Storage `LS` muestra `est_1`..`est_6` (160 B c/u). |

---

# Referencias

- Enunciado oficial del Trabajo Práctico: `TP 2C2026 - EntrenadOS.pdf` (material de la cátedra, no incluido en el repositorio)
- Documento oficial de Pruebas Finales: `2c2026 - EntrenadOS - Pruebas.pdf` (material de la cátedra, no incluido en el repositorio)
- Planificador:
  - [planificador_syscalls.c](../planificador/src/planificador_syscalls.c)
  - [planificador_handlers.c](../planificador/src/planificador_handlers.c)
  - [planificador_sched.c](../planificador/src/planificador_sched.c)
  - [planificador_init.c](../planificador/src/planificador_init.c)
  - [planificador_core.c](../planificador/src/planificador_core.c)
  - [proceso.h](../planificador/src/proceso.h) y [proceso.c](../planificador/src/proceso.c)
  - [test_proceso.c](../planificador/tests/test_proceso.c) y [test_planificador_syscalls.c](../planificador/tests/test_planificador_syscalls.c)
- Core:
  - [mmu.c](../core/src/mmu.c)
  - [core_handlers.c](../core/src/core_handlers.c)
  - [core_init.c](../core/src/core_init.c)
  - [instrucciones.c](../core/src/instrucciones.c) y [syscalls.c](../core/src/syscalls.c)
- Placa:
  - [placa_server.c](../placa/src/placa_server.c)
  - [placa_handlers.c](../placa/src/placa_handlers.c)
  - [placa_paginacion.c](../placa/src/placa_paginacion.c)
  - [placa_consola.c](../placa/src/placa_consola.c)
- Storage:
  - [filesystem.h](../storage/src/filesystem.h) y [filesystem.c](../storage/src/filesystem.c)
  - [journal.c](../storage/src/journal.c)
  - [storage_utils.c](../storage/src/storage_utils.c)
