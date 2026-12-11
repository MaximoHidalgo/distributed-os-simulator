# Guía de Ejecución de Pruebas Finales — EntrenadOS

Instructivo práctico para compilar, ejecutar las **6 pruebas finales** (`01_planificacion` a `06_estabilidad`), inspeccionar logs en vivo o en archivo y correr **Valgrind** tanto en **Windows (con Docker)** como en **Linux / VM oficial (con `Makefile` + `xterm` o terminales manuales)**.

---

## 1. Arquitectura de Ejecución: Windows (Docker) vs. Linux (VM Oficial)

| Entorno | Compilación | Modo Automático (1 comando) | Modo Multi-Terminal Interactiva |
| :--- | :--- | :--- | :--- |
| **Linux / VM oficial** | `make all` (o `make debug` para Valgrind) | `make run_<escenario>` (abre ventanas `xterm` separadas) | 4–6 terminales ejecutando `./bin/<modulo>` desde `entregas_finales/` |
| **Windows (Docker)** | `.\run_docker.ps1 build` | `.\run_docker.ps1 <escenario>` (headless + guarda logs por módulo) | 1 contenedor con nombre (`entrenados`) + `docker exec -it entrenados bash` en varias pestañas de PowerShell / Windows Terminal |

> **Por qué `make run_*` no abre ventanas en Docker desde Windows:** Las reglas `run_*` del `Makefile` usan `xterm` (requiere servidor gráfico X11). En Linux nativo / VM funcionan directo; en Windows se reemplazan por `.\run_docker.ps1` o por pestañas de Windows Terminal conectadas al mismo contenedor mediante `docker exec -it`.

> **Orden obligatorio de arranque en todos los escenarios:**
> 1. **Storage** (puerto `8082`)
> 2. **Placa** (puerto `8081`)
> 3. **Planificador** (puerto `8080`)
> 4. **Core(s)** (se conectan a Planificador y Placa)
>
> **Orden recomendado de cierre (para salida limpia y Valgrind en 0 bytes):**
> `Ctrl+C` en **Planificador** (desconecta a los Cores limpiamente) → `Ctrl+C` en **Placa** → `Ctrl+C` en **Storage**.

---

## 2. Cómo Levantar el Entorno en Windows (Docker)

### Opción A — Ejecución rápida con un solo comando (headless + logs completos)

Desde PowerShell, en la raíz del repositorio (`tp-2026-2c-el-anteultimo-paradigma`):

```powershell
# Compilar todo desde cero
.\run_docker.ps1 build

# Correr los 145 tests unitarios (CSpec)
.\run_docker.ps1 test

# Correr cualquier prueba final:
.\run_docker.ps1 plani_fifo
.\run_docker.ps1 plani_rr
.\run_docker.ps1 plani_hrrn
.\run_docker.ps1 memoria_lru
.\run_docker.ps1 memoria_clockm
.\run_docker.ps1 servicios
.\run_docker.ps1 storage_checkpoints
.\run_docker.ps1 storage_fs_lleno
.\run_docker.ps1 journal_a
.\run_docker.ps1 journal_b
.\run_docker.ps1 estabilidad

# Correr los 4 módulos simultáneamente bajo Valgrind:
.\run_docker.ps1 valgrind_suite
```

**Dónde quedan guardados los logs de cada corrida:**
En `pruebasARealizar\entrenados-pruebas-main\entregas_finales\runtime\<escenario>\`:
- `reportes.log` — salida hexadecimal generada por la syscall `REPORT`.
- `logs_headless\storage.out` — salida completa de Storage.
- `logs_headless\placa.out` — salida completa de Placa.
- `logs_headless\planificador.out` — salida completa de Planificador (estados, HRRN, estadísticas).
- `logs_headless\core_1.out`, `core_2.out`, etc. — salida completa de cada Core.

### Opción B — Varias terminales interactivas en Windows (igual que Linux)

Ideal para escribir comandos en vivo (`LS`, `CAT`, `INFO`, `TLS`), ingresar etiquetas manuales en `03_servicios`, o hacer `kill -9` manual en `05_journal` y `06_estabilidad`.

1. **En la Pestaña 1 (PowerShell)**, levantar un contenedor interactivo compartido llamado `entrenados`:
   ```powershell
   docker run --rm -it --name entrenados --user 1000:1000 --sysctl net.ipv4.ip_unprivileged_port_start=1024 -v "${PWD}:/tp" -w /tp/pruebasARealizar/entrenados-pruebas-main/entregas_finales entrenados-dev:latest bash
   ```
2. **En las Pestañas 2, 3, 4 y 5 (PowerShell)**, engancharse al **mismo** contenedor (comparten `127.0.0.1` y los puertos `8080/8081/8082`):
   ```powershell
   docker exec -it entrenados bash
   ```
3. Dentro de esas pestañas ya estás en `/tp/pruebasARealizar/entrenados-pruebas-main/entregas_finales` y podés ejecutar los mismos comandos exactos de Linux detallados en la **Sección 4** (usando `/tp/<modulo>/bin/<modulo>`).

---

## 3. Cómo Ejecutar en Linux / VM Oficial (usando el `Makefile`)

En Linux con entorno gráfico (VM de la cátedra), desde la raíz del repositorio:

```bash
# Compilar todo (con símbolos de debug para Valgrind)
make clean && make all

# Correr tests unitarios
make test-unitarios

# Detener todos los procesos y cerrar ventanas xterm entre pruebas
make stop

# Limpiar archivos .log sueltos
make fueraLogs
```

### Reglas `make` disponibles para las 6 pruebas finales

| Prueba | Comando `Makefile` en Linux | Limpieza previa recomendada del `runtime` |
| :--- | :--- | :--- |
| **1. Planificación (FIFO)** | `make run_01_plani_fifo` | *(la hace automáticamente `prepare_01_planificacion_fifo`)* |
| **1. Planificación (RR)** | `make run_01_plani_rr` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/01_planificacion_rr && mkdir -p .../storage` |
| **1. Planificación (HRRN)** | `make run_01_plani_hrrn` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/01_planificacion_hrrn && mkdir -p .../storage` |
| **2. Memoria (LRU)** | `make run_02_memoria_lru` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/02_memoria_lru && mkdir -p .../storage` |
| **2. Memoria (CLOCK-M)** | `make run_02_memoria_clockm` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/02_memoria_clockm && mkdir -p .../storage` |
| **3. Servicios** | `make run_03_servicios` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/03_servicios && mkdir -p .../storage` |
| **4. Storage (Checkpoints)** | `make run_04_storage_checkpoints` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/04_storage_checkpoints && mkdir -p .../storage` |
| **4. Storage (FS Lleno)** | `make run_04_storage_fs_lleno` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/04_storage_fs_lleno && mkdir -p .../storage` |
| **5. Journal (Corte A)** | `make run_05_journal_a` → cortar Storage → reiniciar Storage → `make run_05_journal_verificar_a` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/05_journal_a && mkdir -p .../storage` |
| **5. Journal (Corte B)** | `make run_05_journal_b` → cortar Storage → reiniciar Storage → `make run_05_journal_verificar_b` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/05_journal_b && mkdir -p .../storage` |
| **6. Estabilidad** | `make run_06_estabilidad` + en caliente `make run_06_estabilidad_core3` / `make run_06_estabilidad_core4` | `rm -rf pruebasARealizar/entrenados-pruebas-main/entregas_finales/runtime/06_estabilidad && mkdir -p .../storage` |

> **Nota importante sobre `Makefile`:** Solo `run_01_plani_fifo` borra automáticamente su carpeta `runtime/` antes de empezar. Antes de repetir cualquier otra prueba (especialmente `04_storage` y `05_journal`), corré `make stop` y borrá la carpeta `runtime/<escenario>` correspondiente para no arrastrar `reportes.log`, `storage.dat` o `journal.log` de una corrida anterior.

---

## 4. Paso a Paso por Prueba (Terminales Manuales — Linux o Docker `exec`)

En todos los comandos siguientes asumimos que **todas las terminales** están posicionadas en:
```bash
# En Linux (ajustar a la ruta de tu repo):
REPO=~/tp-2026-2c-el-anteultimo-paradigma
cd "$REPO/pruebasARealizar/entrenados-pruebas-main/entregas_finales"

# En Docker (Windows Opción B):
REPO=/tp
cd "$REPO/pruebasARealizar/entrenados-pruebas-main/entregas_finales"
```

---

### Prueba 1 — `01_planificacion` (`FIFO`, `RR`, `HRRN`)

Reemplazar `<ALG>` por `FIFO`, `RR` o `HRRN` y `<subalg>` por `fifo`, `rr` o `hrrn`:

```bash
# Preparación previa (Terminal 1)
rm -rf ./runtime/01_planificacion_<subalg> && mkdir -p ./runtime/01_planificacion_<subalg>/storage

# Terminal 1 — Storage
$REPO/storage/bin/storage ./escenarios/01_planificacion/configs/<ALG>/storage.config

# Terminal 2 — Placa
$REPO/placa/bin/placa ./escenarios/01_planificacion/configs/<ALG>/placa.config

# Terminal 3 — Planificador
$REPO/planificador/bin/planificador ./escenarios/01_planificacion/configs/<ALG>/planificador.config PLANIFICACION.asm

# Terminal 4 — Core 1 (1 solo Core)
$REPO/core/bin/core ./escenarios/01_planificacion/configs/core-1.config 1
```

**Qué validar al finalizar (4 Jobs en `EXIT`):**
- `cat ./runtime/01_planificacion_<subalg>/reportes.log` debe contener exactamente los mismos 6 valores en los 3 algoritmos (`78 00 00 00`, `F0 00 00 00` para JID 1; `02 00 00 00`, `04 00 00 00` para JID 2; `06 00 00 00`, `0C 00 00 00` para JID 3).
- **FIFO:** JID 1 ejecuta su primera ráfaga completa antes que JID 2 y JID 3.
- **RR:** JID 1 muestra `## (1) - Desalojado por fin de quantum` y los Jobs cortos (2 y 3) terminan antes que el largo (1).
- **HRRN:** En la segunda ráfaga, JID 2 y JID 3 reportan `04 00 00 00` y `0C 00 00 00` **antes** que JID 1 reporte `F0 00 00 00`, y el log muestra `Prioridad HRRN calculada` y `Estimación próxima ráfaga`.

---

### Prueba 2 — `02_memoria` (`LRU` y `CLOCK-M`)

Reemplazar `<ALG>` por `LRU` o `CLOCK-M` y `<subalg>` por `lru` o `clockm`:

```bash
# Preparación previa
rm -rf ./runtime/02_memoria_<subalg> && mkdir -p ./runtime/02_memoria_<subalg>/storage

# Terminal 1 — Storage
$REPO/storage/bin/storage ./escenarios/02_memoria/configs/<ALG>/storage.config

# Terminal 2 — Placa
$REPO/placa/bin/placa ./escenarios/02_memoria/configs/<ALG>/placa.config

# Terminal 3 — Planificador
$REPO/planificador/bin/planificador ./escenarios/02_memoria/configs/<ALG>/planificador.config MEMORIA.asm

# Terminal 4 — Core 1
$REPO/core/bin/core ./escenarios/02_memoria/configs/core-1.config 1

# Terminal 5 — Core 2
$REPO/core/bin/core ./escenarios/02_memoria/configs/core-2.config 2
```

**Qué validar al finalizar (3 Jobs en `EXIT`):**
- Comparar `reportes.log` de LRU vs CLOCK-M: deben ser **idénticos byte a byte** (`diff <(sort ./runtime/02_memoria_lru/reportes.log) <(sort ./runtime/02_memoria_clockm/reportes.log)` no muestra diferencias).
- En el log de Placa: se observan `## Reemplazo - Marco: ... - JID Víctima: ...` de ambos Jobs, y la cantidad de `## JID: ... - Bajada al Offload` es menor que la de reemplazos (las páginas limpias no se escriben al Offload).

---

### Prueba 3 — `03_servicios` (Loader, Labeler, Logger)

```bash
# Preparación previa
rm -rf ./runtime/03_servicios && mkdir -p ./runtime/03_servicios/storage

# Terminal 1 — Storage
$REPO/storage/bin/storage ./escenarios/03_servicios/configs/storage.config

# Terminal 2 — Placa
$REPO/placa/bin/placa ./escenarios/03_servicios/configs/placa.config

# Terminal 3 — Planificador (INTERACTIVO: espera tus etiquetas por teclado!)
$REPO/planificador/bin/planificador ./escenarios/03_servicios/configs/planificador.config SERVICIOS.asm

# Terminal 4 — Core 1
$REPO/core/bin/core ./escenarios/03_servicios/configs/core-1.config 1

# Terminal 5 — Core 2
$REPO/core/bin/core ./escenarios/03_servicios/configs/core-2.config 2
```

**Interacción manual en Terminal 3 (Planificador):**
Cada vez que aparezca `## (<JID>) - Ingrese 8 caracteres:`, ingresar en orden:
1. `PERRO001` + Enter
2. `GATO0002` + Enter
3. `LORO0003` + Enter

**Qué validar al finalizar (4 Jobs en `EXIT`):**
- Mientras esperás antes de tipear una etiqueta, el Loader sigue procesando otros Jobs sin bloquearse.
- En `./runtime/03_servicios/reportes.log`, las 3 líneas terminan en los hex de `PERRO001` (`50 45 52 52 4F 30 30 31`), `GATO0002` (`47 41 54 4F 30 30 30 32`) y `LORO0003` (`4C 4F 52 4F 30 30 30 33`).

---

### Prueba 4 — `04_storage` (`checkpoints` y `fs_lleno`)

#### Subprueba 4A — Checkpoints (`ST_ENTRENAR.asm`)
```bash
rm -rf ./runtime/04_storage_checkpoints && mkdir -p ./runtime/04_storage_checkpoints/storage

# Terminal 1 — Storage
$REPO/storage/bin/storage ./escenarios/04_storage/configs/checkpoints/storage.config
# Terminal 2 — Placa
$REPO/placa/bin/placa ./escenarios/04_storage/configs/checkpoints/placa.config
# Terminal 3 — Planificador
$REPO/planificador/bin/planificador ./escenarios/04_storage/configs/checkpoints/planificador.config ST_ENTRENAR.asm
# Terminal 4 — Core 1
$REPO/core/bin/core ./escenarios/04_storage/configs/core-1.config 1
```
**Qué validar:**
- JID 0 (`ST_ENTRENAR`) y JID 1 (`ST_CONTINUAR`) finalizan con `EXIT`.
- JID 2 (`ST_LIMPIEZA`): imprime el mismo reporte que JID 1, elimina `modelo_st`, el 2º `DELETE_CHECKPOINT` loguea `Checkpoint inexistente (el Job continúa su ejecución)` y el `LOAD_CHECKPOINT` siguiente finaliza el Job con motivo `CHECKPOINT_INEXISTENTE` (sin ejecutar el `REPORT` final).
- Escribir `LS` en la consola de Storage (y luego reiniciar Storage y volver a escribir `LS`): directorio vacío.

#### Subprueba 4B — FS Lleno (`FS_A.asm`)
```bash
rm -rf ./runtime/04_storage_fs_lleno && mkdir -p ./runtime/04_storage_fs_lleno/storage

# Terminal 1 — Storage
$REPO/storage/bin/storage ./escenarios/04_storage/configs/fs_lleno/storage.config
# Terminal 2 — Placa
$REPO/placa/bin/placa ./escenarios/04_storage/configs/fs_lleno/placa.config
# Terminal 3 — Planificador
$REPO/planificador/bin/planificador ./escenarios/04_storage/configs/fs_lleno/planificador.config FS_A.asm
# Terminal 4 — Core 1
$REPO/core/bin/core ./escenarios/04_storage/configs/core-1.config 1
```
**Qué validar:**
- JID 0 (`FS_A`): continúa ante `DELETE_CHECKPOINT ck_no_existe` y finaliza con `STORAGE_DIRECTORIO_LLENO` al intentar guardar `ck_5` (Storage loguea `## ERROR - Directorio lleno al intentar guardar: ck_5`).
- JID 1 (`FS_B`): finaliza con `STORAGE_SIN_ESPACIO_FAT` al intentar guardar `ck_enorme` (Storage loguea `## ERROR - Falta de espacio en FAT al intentar guardar: ck_enorme`).
- JID 2 (`FS_C`): reutiliza los bloques liberados para `ck_otro` (1472 B), finaliza con `EXIT` y `./runtime/04_storage_fs_lleno/reportes.log` tiene una sola línea: `## (2) - 00 07 0E 15 1C 23 2A 31 38 3F 46 4D 54 5B 62 69`.

---

### Prueba 5 — `05_journal` (`Corte A` y `Corte B`)

#### Corte A (caída ANTES de `COMMIT` — debe descartar V2 y conservar V1)
```bash
rm -rf ./runtime/05_journal_a && mkdir -p ./runtime/05_journal_a/storage

# Paso 1 — Levantar los 4 módulos
# Terminal 1 (Storage):      $REPO/storage/bin/storage ./escenarios/05_journal/configs/A/storage.config
# Terminal 2 (Placa):        $REPO/placa/bin/placa ./escenarios/05_journal/configs/A/placa.config
# Terminal 3 (Planificador): $REPO/planificador/bin/planificador ./escenarios/05_journal/configs/A/planificador.config JOURNAL.asm
# Terminal 4 (Core 1):       $REPO/core/bin/core ./escenarios/05_journal/configs/core-1.config 1
```
1. Esperar en Terminal 1 (Storage) a que termine el asiento 1 (`APPLIED`) y aparezca `## Asiento: 2 - Modificacion: OP_WRITE` (mientras duerme en `RETARDO_COMMIT=10000` antes de `COMMIT`).
2. Matar Storage abruptamente desde otra terminal: `killall -9 storage` (o `kill -9 <PID>`).
3. Cerrar Placa, Planificador y Core (`Ctrl+C`), y **NO borrar `runtime/05_journal_a`**.
4. Reiniciar Storage con el mismo comando: debe loguear `## Recuperación - Asiento: 2 - DESCARTADO`.
5. En la consola de Storage ejecutar `LS` (muestra `modelo` de **256 bytes**) y `CAT modelo 16` (muestra `56312D...`, es decir `V1-...`).
6. Levantar Placa, Planificador con `JOURNAL_VERIFICAR_A.asm` y Core 1 → `reportes.log` muestra el inicio y fin de `VERSION_1.bin`.
7. Reiniciar Storage una segunda vez y correr `LS`: el contenido sigue intacto (idempotente).

#### Corte B (caída DESPUÉS de `COMMIT` y ANTES de `APPLIED` — debe re-aplicar V2)
Mismos pasos usando `./escenarios/05_journal/configs/B/` y `runtime/05_journal_b`:
1. Matar Storage con `killall -9 storage` ni bien aparezca `## Nueva marca en asiento: 2: - COMMIT` (mientras demora escribiendo los 8 bloques con `RETARDO_ACCESO_BLOQUE=500`).
2. Reiniciar Storage: debe loguear `## Recuperación - Asiento: 2 - APLICADO` y `LS` muestra `modelo` de **512 bytes** (`CAT modelo 16` → `56322D...`, es decir `V2-...`).
3. Verificar con `JOURNAL_VERIFICAR_B.asm` → `reportes.log` muestra el inicio y fin de `VERSION_2.bin`.

---

### Prueba 6 — `06_estabilidad` (Dinámica de Cores + Memoria + Storage)

```bash
rm -rf ./runtime/06_estabilidad && mkdir -p ./runtime/06_estabilidad/storage

# Terminal 1 — Storage
$REPO/storage/bin/storage ./escenarios/06_estabilidad/configs/storage.config
# Terminal 2 — Placa
$REPO/placa/bin/placa ./escenarios/06_estabilidad/configs/placa.config
# Terminal 3 — Planificador
$REPO/planificador/bin/planificador ./escenarios/06_estabilidad/configs/planificador.config ESTABILIDAD.asm
# Terminal 4 — Core 1
$REPO/core/bin/core ./escenarios/06_estabilidad/configs/core-1.config 1
# Terminal 5 — Core 2
$REPO/core/bin/core ./escenarios/06_estabilidad/configs/core-2.config 2
```

**Dinámica en caliente durante la ejecución:**
1. Con Jobs en `READY`, abrir Terminal 6 y conectar **Core 3**:
   `$REPO/core/bin/core ./escenarios/06_estabilidad/configs/core-3.config 3`
2. Mientras **Core 2** está ejecutando, matarlo abruptamente (`kill -9 <PID_CORE_2>`): Planificador loguea `CORE 2 desconectado mientras ejecutaba PID X - Reencolando a READY` y el Job continúa en otro Core.
3. Reconectar **Core 2** en Terminal 5 y levantar **Core 4** en Terminal 7:
   `$REPO/core/bin/core ./escenarios/06_estabilidad/configs/core-4.config 4`

**Qué validar al finalizar los 13 Jobs en `EXIT` (~8–9 minutos):**
- `./runtime/06_estabilidad/reportes.log` tiene **12 líneas** (Jobs 1 a 12).
- En la consola de **Placa**, escribir `INFO` y `TLS`:
  - `Memoria RAM Ocupada: 0.00% (0/64 frames)`, `Lockeados: 0`, `Offload Ocupado: 0.00% (0/128 bloques)`, `Cantidad de Jobs actuales: 0`, `TLS` vacío.
- En la consola de **Storage**, escribir `LS`: aparecen `est_1` a `est_6` de `160` bytes cada uno.

---

## 5. Cómo Correr cualquier Módulo bajo Valgrind

Para inspeccionar leaks de un módulo puntual en cualquier prueba, anteponer el comando de Valgrind en la terminal de ese módulo (compilado previamente con `make all` o `make debug`):

```bash
valgrind --leak-check=full --show-leak-kinds=definite,indirect \
  $REPO/core/bin/core ./escenarios/02_memoria/configs/core-1.config 1
```

Al finalizar la prueba, cerrar en orden con `Ctrl+C`: **Planificador → Placa → Storage** (los Cores salen solos al desconectarse el Planificador). Los 4 módulos ejecutan sus rutinas `finalizar_entorno_*` / `finalizarPlanificador` liberando todo el heap (`0 definitely lost`, `0 indirectly lost`).

---

# Referencias

- Documento oficial de Pruebas Finales: [2c2026 - EntrenadOS - Pruebas.pdf](../2c2026%20-%20EntrenadOS%20-%20Pruebas.pdf)
- Enunciado oficial del TP: [TP 2C2026 - EntrenadOS.pdf](../TP%202C2026%20-%20EntrenadOS.pdf)
- Orquestación Linux (`xterm`): [Makefile](../Makefile)
- Escenarios, scripts y datos oficiales: [entregas_finales/](../pruebasARealizar/entrenados-pruebas-main/entregas_finales/)
- Informe de auditoría integral: [AUDITORIA_FINAL_Y_CORRECCIONES.md](./AUDITORIA_FINAL_Y_CORRECCIONES.md)
