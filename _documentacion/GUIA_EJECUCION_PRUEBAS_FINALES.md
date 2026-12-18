# Guía de Ejecución de Pruebas Finales — EntrenadOS (4 PCs)

Instructivo operativo para compilar, configurar IPs, limpiar estado entre corridas y ejecutar las **6 pruebas finales** (`01_planificacion` a `06_estabilidad`) en **4 máquinas separadas** (un módulo por PC), más referencia rápida para pruebas locales en 1 sola PC y auditoría con Valgrind.

---

## 1. Arquitectura en 4 PCs y Configuración de Red

### Distribución de módulos y puertos

| PC | Módulo | Puerto que escucha | Qué conecta hacia afuera |
| :--- | :--- | :---: | :--- |
| **PC 1** | **Storage** | `8082` | Ninguno (es servidor puro) |
| **PC 2** | **Placa** | `8081` | Ninguno (es servidor puro) |
| **PC 3** | **Planificador** | `8080` | Conecta a **Placa** (`IP_PLACA:8081`) y **Storage** (`IP_STORAGE:8082`) |
| **PC 4** | **Core(s)** (1 a 4 instancias) | — | Cada Core conecta a **Planificador** (`IP_PLANIFICADOR:8080`) y **Placa** (`IP_PLACA:8081`) |

> **Por qué se usan 3 puertos y no 4+:** los **Cores** son clientes puros (no abren ningún socket servidor). El Planificador mantiene la conexión TCP que abrió cada Core y le envía las interrupciones (`FIN_QUANTUM`, etc.) por ese mismo canal.

### Paso previo único en las 4 PCs (compilación + IPs)

1. **En las 4 PCs**, clonar/actualizar el repo y compilar desde la raíz:
   ```bash
   make all        # o `make release` para la entrega; `make debug` solo si piden Valgrind
   ```
2. **Obtener las IPs** de las PCs servidoras (correr `hostname -I` o `ip -4 addr show` en PC 1, PC 2 y PC 3):
   - `IP_STORAGE` = IP de **PC 1**
   - `IP_PLACA` = IP de **PC 2**
   - `IP_PLANIFICADOR` = IP de **PC 3**
3. **Configurar las IPs** (solo hace falta tocar **PC 3** y **PC 4**; PC 1 y PC 2 no tienen IPs de destino):
   - **En PC 3 (Planificador)** — actualizar todos los `.config` de `planificador/configs/` de una sola vez:
     ```bash
     # Reemplazar X.Y por los dos últimos octetos reales de PC 2 (Placa) y PC 1 (Storage)
     sed -i 's/^IP_PLACA=.*/IP_PLACA=192.168.X.Y/' planificador/configs/*.config
     sed -i 's/^IP_STORAGE=.*/IP_STORAGE=192.168.A.B/' planificador/configs/*.config

     # Verificar que todas quedaron completas:
     grep -rn "^IP_" planificador/configs/
     ```
   - **En PC 4 (Core)** — editar `core/configs/core.config`:
     ```bash
     sed -i 's/^IP_PLANIFICADOR=.*/IP_PLANIFICADOR=192.168.C.D/' core/configs/core.config
     sed -i 's/^IP_PLACA=.*/IP_PLACA=192.168.X.Y/' core/configs/core.config

     cat core/configs/core.config
     ```

> **Directorio de ejecución:** Los archivos `*_prueba*.config` dentro de `storage/configs/`, `placa/configs/`, `planificador/configs/` y `core/configs/` usan rutas relativas (`../pruebasARealizar/...`, `./data/...`, `./reportes_*.log`). Por eso **cada terminal debe pararse dentro de la carpeta de su módulo** (`cd storage`, `cd placa`, `cd planificador`, `cd core`) antes de lanzar `./bin/<modulo>`.

---

## 2. Limpieza entre Pruebas: Cuándo usar `make limpiar-prueba` (y cuándo NO)

El repositorio incluye la regla `make limpiar-prueba` en el [Makefile](../Makefile), diseñada específicamente para el día de la evaluación:

```bash
# Desde la raíz del repositorio:
make limpiar-prueba

# Si la terminal ya está parada dentro de storage/, placa/, planificador/ o core/:
make -C .. limpiar-prueba
```

### Qué borra y qué conserva

| Comando | Borra logs (`*.log`) y reportes | Borra `storage/data/*`, `placa/data/*`, `runtime/*` | Borra binarios (`bin/`, `obj/`) |
| :--- | :---: | :---: | :---: |
| **`make limpiar-prueba`** | Sí | Sí | **No** (no hace falta recompilar) |
| `make fueraLogs` | Sí | No | No |
| `make clean` | No | No | **Sí** (**NO usar entre pruebas**) |

### Regla de oro por PC

- **PC 1 (Storage) — CRÍTICO:** Storage persiste `storage.dat` y `journal.log` a propósito. Si dos pruebas usan la misma carpeta `PATH_STORAGE` (por ejemplo, `04_storage` parte 1 y parte 2 comparten `./data/prueba_storage_entrenar/`) o si repetís una prueba, **tenés que limpiar antes de arrancar**.
- **PC 3 (Planificador) — IMPORTANTE:** tanto `PLANIFICADOR.log` como `PATH_REPORTES` se abren en modo **append** (`"a"`). En particular, `planificador_pruebaMemoria.config` usa `./reportes.log` tanto para **LRU** como para **CLOCK-M**: si no limpiás entre ambas, se mezclan los dos reportes en el mismo archivo.
- **PC 2 (Placa) y PC 4 (Core) — RECOMENDADO:** Placa ya trunca `offload*.dat` en cero con `"wb+"` al arrancar y Core no persiste datos, pero correr `make -C .. limpiar-prueba` entre pruebas deja `PLACA.log` y `CORE_*.log` limpios sin mezclar corridas.

> **CUÁNDO NO USAR `make limpiar-prueba` (¡MUY IMPORTANTE!):**
> Nunca ejecutes `make limpiar-prueba` en **PC 1 (Storage)** en el medio de una misma prueba cuando te pidan reiniciar Storage para comprobar persistencia o recuperación del journal:
> - **Prueba 04 (Storage):** NO limpiar antes de los reinicios de verificación (pasos 3 y 7). **SÍ** limpiar en el paso 4 (al pasar de `ST_ENTRENAR.asm` a `FS_A.asm`).
> - **Prueba 05 (Journaling):** NO limpiar después de matar Storage con `kill -9` ni entre el 1er y el 2do reinicio de Storage (ni antes de correr `JOURNAL_VERIFICAR_A.asm` / `JOURNAL_VERIFICAR_B.asm`), porque borrarías `storage.dat` y `journal.log` antes de la recuperación. Si en esos reinicios solo querés limpiar logs sin tocar `storage/data/`, usá `make -C .. fueraLogs` (o directamente no limpies nada hasta terminar la subprueba).

---

## 3. Orden Obligatorio de Arranque y Cierre (en TODAS las pruebas)

### Arranque (respetar el orden y esperar cada cartel antes de pasar a la siguiente PC)

1. **PC 1 (Storage):** lanzar `./bin/storage ...` → **esperar** a ver:
   `Servidor de Storage escuchando en puerto 8082`
2. **PC 2 (Placa):** lanzar `./bin/placa ...` → **esperar** a ver:
   `Servidor Placa escuchando en el puerto 8081`
3. **PC 3 (Planificador):** lanzar `./bin/planificador ... <SCRIPT.asm>` → **esperar** a ver:
   `Servidor escuchando en 8080`
4. **PC 4 (Core/s):** lanzar `./bin/core ./configs/core.config <ID>` (una terminal por cada Core que pida la prueba, con IDs `1`, `2`, `3`, `4`).

### Cierre ordenado (al terminar cada prueba)

1. `Ctrl+C` en **PC 3 (Planificador)** → desconecta a los Cores limpiamente (los Cores salen solos).
2. `Ctrl+C` en **PC 2 (Placa)**.
3. `Ctrl+C` en **PC 1 (Storage)**.

*(Si algún Core quedó abierto en PC 4, cerrarlo con un solo `Ctrl+C`.)*

---

## 4. Paso a Paso de las 6 Pruebas Finales (en 4 PCs)

En cada PC, posicionarse primero en su carpeta:
- PC 1: `cd storage`
- PC 2: `cd placa`
- PC 3: `cd planificador`
- PC 4: `cd core`

---

### Prueba 01 — Planificación (`FIFO`, `RR`, `HRRN`)

Se ejecuta 3 veces cambiando únicamente el `.config` de Planificador (`FIFO`, luego `RR`, luego `HRRN`), siempre con **1 solo Core**.

**Antes de cada algoritmo (`FIFO`, `RR`, `HRRN`):**
- En las 4 PCs: `make -C .. limpiar-prueba` *(o guardar antes `planificador/reportes_planificacion_<alg>.log` si querés comparar los 3 reportes al final)*.

**Comandos por PC:**
- **PC 1 (Storage):**
  ```bash
  ./bin/storage ./configs/storage_pruebaPlanificacion.config
  ```
- **PC 2 (Placa):**
  ```bash
  ./bin/placa ./configs/placa_pruebaPlanificacion.config
  ```
- **PC 3 (Planificador):** elegir según la corrida:
  ```bash
  # Corrida 1 — FIFO:
  ./bin/planificador ./configs/planificador_pruebaPlanificacion_FIFO.config PLANIFICACION.asm

  # Corrida 2 — RR:
  ./bin/planificador ./configs/planificador_pruebaPlanificacion_RR.config PLANIFICACION.asm

  # Corrida 3 — HRRN:
  ./bin/planificador ./configs/planificador_pruebaPlanificacion_HRRN.config PLANIFICACION.asm
  ```
- **PC 4 (Core — 1 terminal):**
  ```bash
  ./bin/core ./configs/core.config 1
  ```

**Qué verificar al terminar los 4 Jobs (`PID 0` a `3` en `EXIT`):**
- `cat ./reportes_planificacion_<alg>.log` en PC 3: los 3 algoritmos producen exactamente los mismos 6 valores (`78 00 00 00` y `F0 00 00 00` para JID 1; `02 00 00 00` y `04 00 00 00` para JID 2; `06 00 00 00` y `0C 00 00 00` para JID 3).
- **FIFO:** JID 1 corre su primera ráfaga completa antes que JID 2 y JID 3.
- **RR:** JID 1 se desaloja por fin de quantum y los Jobs cortos (2 y 3) terminan antes que JID 1.
- **HRRN:** en la segunda ráfaga, JID 2 y JID 3 reportan antes que JID 1 y el log muestra `Prioridad HRRN calculada` y `Estimación próxima ráfaga`.

---

### Prueba 02 — Memoria (`LRU` y `CLOCK-M`)

Se ejecuta 2 veces cambiando únicamente el `.config` de Placa (`LRU` y luego `CLOCK-M`), con **2 Cores**.

**Antes de LRU:**
- En las 4 PCs: `make -C .. limpiar-prueba`

**Comandos por PC (Corrida 1 — LRU):**
- **PC 1 (Storage):**
  ```bash
  ./bin/storage ./configs/storage_pruebaMemoria.config
  ```
- **PC 2 (Placa):**
  ```bash
  ./bin/placa ./configs/placa_pruebaMemoria.config
  ```
- **PC 3 (Planificador):**
  ```bash
  ./bin/planificador ./configs/planificador_pruebaMemoria.config MEMORIA.asm
  ```
- **PC 4 (Cores — 2 terminales):**
  ```bash
  # Terminal A:
  ./bin/core ./configs/core.config 1
  # Terminal B:
  ./bin/core ./configs/core.config 2
  ```

**Antes de pasar a CLOCK-M:**
- Cerrar todos los módulos.
- En PC 3, respaldar el reporte de LRU si querés compararlo con `diff` (porque `planificador_pruebaMemoria.config` vuelve a escribir en `./reportes.log`):
  ```bash
  cp ./reportes.log /tmp/reportes_lru.log
  ```
- Correr `make -C .. limpiar-prueba` en las 4 PCs.

**Comandos por PC (Corrida 2 — CLOCK-M):**
- **PC 1 (Storage):** igual (`./bin/storage ./configs/storage_pruebaMemoria.config`).
- **PC 2 (Placa):** cambia a CLOCK-M:
  ```bash
  ./bin/placa ./configs/placa_pruebaMemoria_CLOCKM.config
  ```
- **PC 3 (Planificador):** igual (`./bin/planificador ./configs/planificador_pruebaMemoria.config MEMORIA.asm`).
- **PC 4 (Cores — 2 terminales):** igual (`core 1` y `core 2`).

**Qué verificar al terminar los 3 Jobs (`PID 0`, `1`, `2` en `EXIT`):**
- En PC 3: `diff <(sort /tmp/reportes_lru.log) <(sort ./reportes.log)` no debe mostrar diferencias (reportes idénticos byte a byte entre LRU y CLOCK-M).
- En PC 2 (`PLACA.log`): se ven reemplazos de páginas de ambos Jobs y menos `Bajada al Offload` que reemplazos totales (solo bajan las páginas sucias).

---

### Prueba 03 — Servicios (`Loader`, `Labeler`, `Logger`)

Se ejecuta con **2 Cores** e interacción manual por teclado en **PC 3 (Planificador)**.

**Antes de empezar:**
- En las 4 PCs: `make -C .. limpiar-prueba`

**Comandos por PC:**
- **PC 1 (Storage):**
  ```bash
  ./bin/storage ./configs/storage_pruebaServicios.config
  ```
- **PC 2 (Placa):**
  ```bash
  ./bin/placa ./configs/placa_pruebaServicios.config
  ```
- **PC 3 (Planificador — INTERACTIVO):**
  ```bash
  ./bin/planificador ./configs/planificador_pruebaServicios.config SERVICIOS.asm
  ```
- **PC 4 (Cores — 2 terminales):**
  ```bash
  # Terminal A:
  ./bin/core ./configs/core.config 1
  # Terminal B:
  ./bin/core ./configs/core.config 2
  ```

**Interacción manual en PC 3 (Planificador):**
Cada vez que aparezca `## (<JID>) - Ingrese 8 caracteres:`, escribir y presionar Enter:
1. `PERRO001`
2. `GATO0002`
3. `LORO0003`

*(Podés demorar unos segundos a propósito antes de escribir una etiqueta para mostrar que el Loader sigue procesando otros Jobs sin bloquearse.)*

**Qué verificar al terminar los 4 Jobs (`PID 0` a `3` en `EXIT`):**
- En PC 3 (`cat ./reportes_servicios.log`): las 3 líneas terminan en los bytes ASCII en hex de `PERRO001` (`50 45 52 52 4F 30 30 31`), `GATO0002` (`47 41 54 4F 30 30 30 32`) y `LORO0003` (`4C 4F 52 4F 30 30 30 33`).

---

### Prueba 04 — Storage (`Checkpoints` + `FS Lleno`)

Esta prueba tiene **2 partes seguidas** con reinicios intermedios de Storage para verificar persistencia, usando **1 solo Core**.

#### Parte 1 — Checkpoints (`ST_ENTRENAR.asm`)

**Antes de empezar:**
- En las 4 PCs: `make -C .. limpiar-prueba`

**1. Levantar los 4 módulos:**
- **PC 1 (Storage):**
  ```bash
  ./bin/storage ./configs/storage_pruebaStorage_checkpoints.config
  ```
- **PC 2 (Placa):**
  ```bash
  ./bin/placa ./configs/placa_pruebaStorage_checkpoints.config
  ```
- **PC 3 (Planificador):**
  ```bash
  ./bin/planificador ./configs/planificador_pruebaStorage.config ST_ENTRENAR.asm
  ```
- **PC 4 (Core — 1 terminal):**
  ```bash
  ./bin/core ./configs/core.config 1
  ```

**2. Esperar que finalicen los 3 Jobs (`PID 0`, `1`, `2`) y verificar en PC 1 (Storage):**
- Escribir `LS` en la consola de Storage → debe mostrar el directorio **vacío**.

**3. Reiniciar solo Storage (NO correr `make limpiar-prueba` aquí):**
- En **PC 1 (Storage)**: `Ctrl+C` y volver a levantar exactamente el mismo comando:
  ```bash
  ./bin/storage ./configs/storage_pruebaStorage_checkpoints.config
  ```
- Escribir `LS` nuevamente → el directorio sigue **vacío**.

#### Paso 4 — Cierre total y limpieza obligatoria de `PATH_STORAGE`

- Cerrar todos los módulos (`Ctrl+C` en PC 3 → PC 2 → PC 1).
- **AQUÍ SÍ limpiar** (ambos configs de Storage usan `./data/prueba_storage_entrenar/`):
  - En las 4 PCs: `make -C .. limpiar-prueba` *(o al menos `rm -rf ./data/prueba_storage_entrenar/*` en PC 1 y borrar `./reportes_storage.log` en PC 3 si querés el reporte separado)*.

#### Parte 2 — FS Lleno (`FS_A.asm`)

**5. Levantar los 4 módulos con los configs de la segunda columna:**
- **PC 1 (Storage):**
  ```bash
  ./bin/storage ./configs/storage_pruebaStorage_fsLleno.config
  ```
- **PC 2 (Placa):**
  ```bash
  ./bin/placa ./configs/placa_pruebaStorage_fsLleno.config
  ```
- **PC 3 (Planificador):**
  ```bash
  ./bin/planificador ./configs/planificador_pruebaStorage.config FS_A.asm
  ```
- **PC 4 (Core — 1 terminal):**
  ```bash
  ./bin/core ./configs/core.config 1
  ```

**6. Esperar finalización de los 3 Jobs (`PID 0`, `1`, `2`) y ejecutar `LS` en PC 1 (Storage):**
- Deben figurar exactamente 4 checkpoints ocupados: `ck_1` (`64`), `ck_grande` (`128`), `ck_otro` (`1472`) y `ck_4` (`64`).
- En PC 3 (`cat ./reportes_storage.log`): línea de `PID 2` con `00 07 0E 15 1C 23 2A 31 38 3F 46 4D 54 5B 62 69`.

**7. Reiniciar solo Storage (NO correr `make limpiar-prueba` aquí):**
- En **PC 1 (Storage)**: `Ctrl+C` y volver a lanzar `./bin/storage ./configs/storage_pruebaStorage_fsLleno.config`.
- Escribir `LS` → deben persistir exactamente los mismos 4 checkpoints con idénticos tamaños y bloques iniciales.

---

### Prueba 05 — Journaling (`Corte A` y `Corte B`)

Se ejecuta con **1 solo Core**. En ambos casos se mata Storage abruptamente con `kill -9` (en otra terminal de PC 1) para simular un corte de energía.

#### Corte A — Caída ANTES de `COMMIT` (descarta V2, conserva V1 de 256 bytes)

**Antes de empezar:**
- En las 4 PCs: `make -C .. limpiar-prueba`

**1. Levantar los 4 módulos:**
- **PC 1 (Storage):**
  ```bash
  ./bin/storage ./configs/storage_pruebaJournal_A.config
  ```
- **PC 2 (Placa):**
  ```bash
  ./bin/placa ./configs/placa_pruebaJournal.config
  ```
- **PC 3 (Planificador):**
  ```bash
  ./bin/planificador ./configs/planificador_pruebaJournal.config JOURNAL.asm
  ```
- **PC 4 (Core — 1 terminal):**
  ```bash
  ./bin/core ./configs/core.config 1
  ```

**2. Provocar la caída antes de `COMMIT`:**
- Mirar **PC 1 (Storage)**: esperar que el **asiento 1** llegue a `APPLIED` y que aparezca `## Asiento: 2 - Modificacion: OP_WRITE`. En ese momento Storage queda dormido `10 segundos` (`RETARDO_COMMIT=10000`) antes de escribir `COMMIT`.
- En **una segunda terminal de PC 1**, matar Storage abruptamente:
  ```bash
  killall -9 storage
  ```
- Cerrar Placa (PC 2), Planificador (PC 3) y Core (PC 4) con `Ctrl+C`. **NO correr `make limpiar-prueba` en PC 1.**

**3. Reiniciar Storage y verificar recuperación (NO limpiar PC 1):**
- En **PC 1 (Storage)**:
  ```bash
  ./bin/storage ./configs/storage_pruebaJournal_A.config
  ```
- Debe loguear: `## Recuperación - Asiento: 2 - DESCARTADO`.
- En la consola de Storage ejecutar:
  - `LS` → `modelo` de **256 bytes**.
  - `CAT modelo 16` → `56312D424C4F5155452D30302D313131` (`V1-BLOQUE-00-111`).

**4. Reiniciar Storage una segunda vez (idempotencia — NO limpiar PC 1):**
- `Ctrl+C` en PC 1 → relanzar `./bin/storage ./configs/storage_pruebaJournal_A.config` → volver a ejecutar `LS` y `CAT modelo 16` (mismo resultado).

**5. Verificar con `JOURNAL_VERIFICAR_A.asm` (manteniendo Storage levantado en PC 1):**
- Levantar **PC 2 (Placa)** con `./configs/placa_pruebaJournal.config`.
- Levantar **PC 3 (Planificador)** con:
  ```bash
  ./bin/planificador ./configs/planificador_pruebaJournal.config JOURNAL_VERIFICAR_A.asm
  ```
- Levantar **PC 4 (Core 1)** con `./bin/core ./configs/core.config 1`.
- Revisar `./reportes_journal.log` en PC 3 → reporta inicio y fin de `VERSION_1.bin`.

---

#### Corte B — Caída DESPUÉS de `COMMIT` y ANTES de `APPLIED` (re-aplica V2 de 512 bytes)

**Antes de empezar Corte B:**
- Cerrar los 4 módulos y correr `make -C .. limpiar-prueba` en las 4 PCs.

**1. Levantar los 4 módulos** (mismos comandos que Corte A, cambiando únicamente Storage en PC 1):
- **PC 1 (Storage):**
  ```bash
  ./bin/storage ./configs/storage_pruebaJournal_B.config
  ```
- **PC 2 (Placa):** `./bin/placa ./configs/placa_pruebaJournal.config`
- **PC 3 (Planificador):** `./bin/planificador ./configs/planificador_pruebaJournal.config JOURNAL.asm`
- **PC 4 (Core 1):** `./bin/core ./configs/core.config 1`

**2. Provocar la caída después de `COMMIT` y antes de `APPLIED`:**
- Mirar **PC 1 (Storage)**: dejar pasar el asiento 1 (`APPLIED`) y esperar a que aparezca exactamente:
  `## Nueva marca en asiento: 2: - COMMIT`
- Inmediatamente (hay ~4 segundos mientras escribe los 8 bloques con `RETARDO_ACCESO_BLOQUE=500`), ejecutar en otra terminal de PC 1:
  ```bash
  killall -9 storage
  ```
- Cerrar PC 2, PC 3 y PC 4 con `Ctrl+C`. **NO correr `make limpiar-prueba` en PC 1.**

**3. Reiniciar Storage y verificar recuperación (NO limpiar PC 1):**
- Relanzar `./bin/storage ./configs/storage_pruebaJournal_B.config`.
- Debe loguear: `## Recuperación - Asiento: 2 - APLICADO`.
- En la consola de Storage ejecutar:
  - `LS` → `modelo` de **512 bytes**.
  - `CAT modelo 16` → `56322D424C4F5155452D30302D323232` (`V2-BLOQUE-00-222`).

**4. Reiniciar Storage una segunda vez (NO limpiar PC 1):**
- `Ctrl+C` → relanzar → `LS` y `CAT modelo 16` idénticos (sin volver a aplicar ningún asiento).

**5. Verificar con `JOURNAL_VERIFICAR_B.asm` (manteniendo Storage levantado en PC 1):**
- Levantar **PC 2 (Placa)**, **PC 3 (Planificador)** con `JOURNAL_VERIFICAR_B.asm` y **PC 4 (Core 1)**.
- Revisar `./reportes_journal.log` en PC 3 → reporta inicio y fin de `VERSION_2.bin`.

---

### Prueba 06 — Estabilidad General (Dinámica de Cores en Caliente)

**Antes de empezar:**
- En las 4 PCs: `make -C .. limpiar-prueba`

**1. Levantar los 4 módulos (inicialmente con 2 Cores en PC 4):**
- **PC 1 (Storage):**
  ```bash
  ./bin/storage ./configs/storage_pruebaEstabilidad.config
  ```
- **PC 2 (Placa):**
  ```bash
  ./bin/placa ./configs/placa_pruebaEstabilidad.config
  ```
- **PC 3 (Planificador):**
  ```bash
  ./bin/planificador ./configs/planificador_pruebaEstabilidad.config ESTABILIDAD.asm
  ```
- **PC 4 (Cores — abrir 4 terminales preparadas, arrancar solo las 2 primeras):**
  ```bash
  # Terminal A (Core 1):
  ./bin/core ./configs/core.config 1
  # Terminal B (Core 2):
  ./bin/core ./configs/core.config 2
  ```

**2. Dinámica en caliente (qué mirar en cada consola y cuándo actuar):**

| Paso | Dónde mirar | Señal exacta que aparece | Qué hacer en **PC 4 (Cores)** | Ventana de reacción |
| :---: | :--- | :--- | :--- | :--- |
| **A** | **PC 3 (Planificador)** | `## (1) Pasa del estado NEW al estado READY` (y `PID 2, 3...`) | Conectar **Core 3** y **Core 4** en Terminales C y D:<br>`./bin/core ./configs/core.config 3`<br>`./bin/core ./configs/core.config 4` | Amplia (~10–20 s; podés conectarlos apenas veas Jobs en `READY`) |
| **B** | **PC 4 — Terminal B (Core 2)** | `## JID: <X> - Ejecutando: FORWARD - ...` o `BACKWARD` | Desconectar **Core 2** con `Ctrl+C` (o `kill -9 <PID>`). En PC 3 verás `CORE 2 desconectado mientras ejecutaba PID X - Reencolando a READY`. | ~5–15 s (cada Job hace varios ciclos de `FORWARD`/`BACKWARD`) |
| **C** | **PC 4 — Terminal B** | *(esperar ~10–15 s tras el paso B)* | Reconectar **Core 2**: `./bin/core ./configs/core.config 2` | Tranquila |
| **D** | **PC 4 — Terminal C (Core 3)** | `## JID: <Y> - Ejecutando: FORWARD - ...` o `BACKWARD` | *(Opcional si piden una segunda desconexión)* Desconectar **Core 3** con `Ctrl+C`, esperar ~10 s y reconectar `./bin/core ./configs/core.config 3`. | ~5–15 s |

**3. Qué validar al finalizar los 13 Jobs (`PID 0` a `12` en `EXIT`):**
- **PC 2 (Placa)** — escribir `INFO` y `TLS` en su consola:
  - `Memoria RAM Ocupada: 0.00% (0/64 frames)`
  - `Frames Libres: 64 | Lockeados: 0 | Totales: 64`
  - `Offload Ocupado: 0.00% (0/128 bloques)`
  - `Cantidad de Jobs actuales: 0`
  - `TLS` vacío.
- **PC 1 (Storage)** — escribir `LS` en su consola:
  - 6 checkpoints `est_1` a `est_6`, todos de `160` bytes.
- **PC 3 (Planificador):**
  - `wc -l ./reportes_estabilidad.log` → exactamente **12 líneas** (Jobs `1` a `12`).
- **Sin esperas activas:** `ps -eo pid,stat,pcpu,comm | grep -E "storage|placa|planificador|core"` debe mostrar procesos durmiendo (`Sl+`/`S+`) con ~`0.0%` CPU al finalizar.

---

## 5. Ejecución Local en 1 Sola PC (Práctica con `Makefile`)

Para practicar todo en una sola máquina Linux con entorno gráfico (`xterm`), el [Makefile](../Makefile) tiene reglas que compilan, cierran procesos previos, verifican puertos `8080`/`8081`/`8082` y **limpian automáticamente `runtime/<prueba>` y los `.log`** mediante `PREPARE_FINAL_RUNTIME`:

```bash
make run_01_plani_fifo          # o run_01_plani_rr / run_01_plani_hrrn
make run_02_memoria_lru         # o run_02_memoria_clockm
make run_03_servicios
make run_04_storage_checkpoints # y luego run_04_storage_fs_lleno
make run_05_journal_a           # tras kill -9 y reiniciar Storage: make run_05_journal_verificar_a
make run_05_journal_b           # tras kill -9 y reiniciar Storage: make run_05_journal_verificar_b
make run_06_estabilidad         # y en caliente: make run_06_estabilidad_core3 / core4
```

Para cerrar todas las ventanas y procesos en local: `make stop`.

---

## 6. Auditoría con Valgrind

Si en la evaluación piden verificar ausencia de memory leaks en un módulo:

1. Compilar con símbolos de debug desde la raíz:
   ```bash
   make debug
   ```
2. Lanzar el módulo anteponiendo `valgrind` (ejemplo con Core en PC 4):
   ```bash
   valgrind --leak-check=full --show-leak-kinds=definite,indirect --track-origins=yes \
     ./bin/core ./configs/core.config 1
   ```
3. Al finalizar la prueba, cerrar en orden con `Ctrl+C`: **Planificador → Placa → Storage**.
   - **Core, Planificador y Storage:** `All heap blocks were freed -- no leaks are possible` (`0 errors`).
   - **Placa:** `0 definitely lost`, `0 indirectly lost`, `0 possibly lost`, `0 errors` (los bloques `still reachable` pertenecen internamente a `libreadline`/`ncurses` de la consola interactiva).

---

# Referencias

- Orquestación y reglas `limpiar-prueba` / `run_*`: [Makefile](../Makefile)
- Configs por módulo para 4 PCs:
  - [storage/configs/](../storage/configs/)
  - [placa/configs/](../placa/configs/)
  - [planificador/configs/](../planificador/configs/)
  - [core/configs/core.config](../core/configs/core.config)
- Escenarios, scripts y datos oficiales: [entregas_finales/](../pruebasARealizar/entrenados-pruebas-main/entregas_finales/)
- Evidencias validadas de las 6 pruebas finales: [evidencias_pruebas_finales_completas/](../evidencias_pruebas_finales_completas/)
- Manejo de `PATH_REPORTES` y logs de Storage en Planificador: [planificador_syscalls.c](../planificador/src/planificador_syscalls.c)
- Truncado automático de `PATH_OFFLOAD` en Placa: [placa_offload.c](../placa/src/placa_offload.c)
- Informe de auditoría integral: [AUDITORIA_FINAL_Y_CORRECCIONES.md](./AUDITORIA_FINAL_Y_CORRECCIONES.md)
