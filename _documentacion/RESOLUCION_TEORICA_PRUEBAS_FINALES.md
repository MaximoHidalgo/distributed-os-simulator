# Resolución Teórica Completa de las Pruebas Finales (con Gráficos Gantt)

Documento de referencia teórica de las **6 pruebas de entregas finales** del repositorio oficial de la cátedra (`sisoputnfrba/entrenados-pruebas`, carpeta `entregas_finales/`), calculado analíticamente a partir de los scripts `.asm`, archivos `.bin`, parámetros `.config` y reglas del enunciado para contrastar contra `evidencias_pruebas_finales_completas/`.

---

## 0. Modelo Matemático de Tiempos y Nota de Escala (`Repo 1x` vs `PDF 2x`)

> [!IMPORTANT]
> En el repositorio oficial `sisoputnfrba/entrenados-pruebas` (PR #6, commit `939a0bf`), la cátedra redujo exactamente **a la mitad ($0.5\times$)** los retardos y quantums de las pruebas `01`, `02`, `04` y `06` respecto al PDF inicial v1.0 (`2c2026 - EntrenadOS - Pruebas.pdf`), manteniendo **todas las proporciones intactas**.
> - Todos los cálculos de este documento usan los **valores vigentes del repositorio oficial (`1x`)**.
> - Si alguna evidencia local fue corrida con las configs previas al PR #6 (`PDF 2x`), el **orden de ejecución, transiciones, reemplazos y reportes son idénticos**, y los tiempos teóricos simplemente se multiplican por **$2\times$** (sin sumar latencia de red/IPC ni pausas humanas de arranque entre módulos).

### Costo teórico exacto por operación (sin jitter de IPC/SO)

Sea $T_{\text{mem}} = \text{RETARDO\_MEMORIA}$, $T_{\text{off}} = \text{RETARDO\_OFFLOAD}$, $T_{\text{load}} = \text{RETARDO\_LOADER}$, $T_{\text{blk}} = \text{RETARDO\_ACCESO\_BLOQUE}$ y $T_{\text{com}} = \text{RETARDO\_COMMIT}$:

| Operación | Desglose de accesos a Placa / Storage | Costo teórico puro |
| :--- | :--- | :--- |
| Instrucción solo-CPU (`SET`, `SUM`, `SUB`, `JNZ`, `ALLOC`, `FREE`, `INIT_JOB`, `EXIT`) | `1` Fetch (`LEER_INSTRUCCION`) | $1 \cdot T_{\text{mem}}$ |
| `FORWARD` / `BACKWARD` (con páginas presentes) | `1` Fetch + `2` lecturas (`PEDIR_MARCO` + `LEER_MEMORIA`) + `1` escritura (`PEDIR_MARCO` + `ESCRIBIR_MEMORIA`) | $7 \cdot T_{\text{mem}}$ |
| `UPDATE` (con páginas presentes) | `1` Fetch + `3` lecturas ($3 \times 2$) + `2` escrituras ($2 \times 2$) | $11 \cdot T_{\text{mem}}$ |
| Syscall bloqueante sobre $K$ páginas presentes (traducción en Core) | `1` Fetch + $K \times$ `PEDIR_MARCO` | $(1 + K) \cdot T_{\text{mem}}$ |
| Intento fallido por `Page Fault` en la $(j+1)$-ésima página ($0 \le j < K$) | `1` Fetch + $(j + 1) \times$ `PEDIR_MARCO` | $(2 + j) \cdot T_{\text{mem}}$ |
| `RESOLVER_PAGE_FAULT` (marco libre o víctima limpia `M=0`) | Lectura desde `offload.dat` | $1 \cdot T_{\text{off}}$ |
| `RESOLVER_PAGE_FAULT` (víctima modificada `M=1`) | Bajada de víctima a `offload.dat` + subida de página pedida | $2 \cdot T_{\text{off}}$ |
| Servicio `LOAD_BATCH` (en hilo `Loader`, cola FIFO única) | Espera `RETARDO_LOADER` + `1` `ESCRIBIR_MEMORIA` | $T_{\text{load}} + T_{\text{mem}}$ |
| Servicio `LABEL` (en hilo `Labeler`, cola FIFO única) | Tiempo de tipeo humano $T_{\text{hum}}$ + `1` `ESCRIBIR_MEMORIA` | $T_{\text{hum}} + T_{\text{mem}}$ |
| Servicio `REPORT` (en hilo `Logger`, cola FIFO única) | `1` `LEER_MEMORIA` + append local a `reportes.log` | $1 \cdot T_{\text{mem}}$ |
| `SAVE_CHECKPOINT` de $B$ bloques (éxito) | `1` `LEER_MEMORIA` + `COMMIT` + escritura de $B$ datos + $B_{\text{fat}}$ + $B_{\text{dir}}$ | $T_{\text{mem}} + T_{\text{com}} + (B + B_{\text{fat}} + B_{\text{dir}}) \cdot T_{\text{blk}}$ |
| `LOAD_CHECKPOINT` de $B$ bloques (éxito) | Lectura de $B$ bloques en Storage + `1` `ESCRIBIR_MEMORIA` en Placa | $B \cdot T_{\text{blk}} + T_{\text{mem}}$ |
| `DELETE_CHECKPOINT` (existente) | `COMMIT` + actualización de $B_{\text{fat}} + B_{\text{dir}}$ | $T_{\text{com}} + (B_{\text{fat}} + B_{\text{dir}}) \cdot T_{\text{blk}}$ |

**Leyenda uniforme para todos los diagramas Gantt del documento:**
- `█` = Ejecutando en Core (`EXEC`)
- `▒` = Bloqueado resolviendo `Page Fault` en Placa (`BLOCKED - PF`)
- `▓` = Bloqueado en Servicio de E/S o Storage (`BLOCKED - Loader / Labeler / Logger / Checkpoint`)
- `·` = Esperando CPU en cola `READY` (o `NEW` si el grado de multiprogramación está saturado)

---

## 1. Prueba `01_planificacion` (FIFO, RR y HRRN — 1 Core)

### 1.1 Configuración y anatomía de los Jobs

- **Recursos y retardos (`Repo 1x`):** `1 Core`, `GRADO_MULTIPROGRAMACION = 4`, `TAM_MEMORIA = 1024` (`16` marcos de `64 B`), `T_mem = 50 ms`, `T_off = 250 ms`, `T_load = 1000 ms`, `RR_QUANTUM = 2000 ms`, `ESTIMACION_INICIAL = 500 ms`, `HRRN_ALFA = 0.5`. *(En `PDF 2x`: todos los ms valen el doble).*
- **Jobs creados:**
  - **`JID 0` (`PLANIFICACION.asm`):** ejecuta `INIT_JOB PLANI_LARGO.asm` (`JID 1`), `INIT_JOB PLANI_CORTO_1.asm` (`JID 2`), `INIT_JOB PLANI_CORTO_2.asm` (`JID 3`) y `EXIT`. Total: **4 fetches** ($200\text{ ms}$), **4 syscalls**, **0 PF**.
  - **`JID 1` (`PLANI_LARGO.asm`, 20 iteraciones por bucle)**, **`JID 2` (`PLANI_CORTO_1.asm`, 2 iteraciones)** y **`JID 3` (`PLANI_CORTO_2.asm`, 2 iteraciones)**:
    - Cada uno hace `ALLOC P0 12` (`12 B` $\Rightarrow$ **1 sola página lógica**, pág. `0`; como caben los 3 Jobs en 3 de los 16 marcos, **hay exactamente 1 Page Fault por Job y 0 reemplazos**).
    - Estructura común en 5 ráfagas naturales de CPU (sin desalojo):
      1. **Ráfaga A (hasta PF en `PC 7`):** `ALLOC` + 6 `SET/SUM` ($7 \times 50 = 350\text{ ms}$) + intento fallido de `LOAD_BATCH` (`Fetch` + `PEDIR_MARCO` = $100\text{ ms}$) = **$450\text{ ms}$** $\rightarrow$ `BLOCKED (PF: 250 ms)`.
      2. **Ráfaga B (`PC 7` reintento `LOAD_BATCH`):** **$100\text{ ms}$** $\rightarrow$ `BLOCKED (Loader: 1050 ms en cola FIFO)`.
      3. **Ráfaga C (Bucle 1 + `REPORT 1`):** `SET AX 0`, `SET DX N`, $N \times [\text{FORWARD } (350) + \text{SUB } (50) + \text{JNZ } (50)]$, `SET BX 4`, `REPORT` ($100\text{ ms}$):
         - `JID 1` ($N=20$): $100 + 20 \times 450 + 50 + 100 =$ **$9\,250\text{ ms}$** $\rightarrow$ `Logger (50 ms)`.
         - `JID 2` y `JID 3` ($N=2$): $100 + 2 \times 450 + 50 + 100 =$ **$1\,150\text{ ms}$** $\rightarrow$ `Logger (50 ms)`.
      4. **Ráfaga D (Bucle 2 + `REPORT 2`):** `SET DX N`, $N \times 450\text{ ms}$, `REPORT` ($100\text{ ms}$):
         - `JID 1` ($N=20$): $50 + 9000 + 100 =$ **$9\,150\text{ ms}$** $\rightarrow$ `Logger (50 ms)`.
         - `JID 2` y `JID 3` ($N=2$): $50 + 900 + 100 =$ **$1\,050\text{ ms}$** $\rightarrow$ `Logger (50 ms)`.
      5. **Ráfaga E (`FREE` + `EXIT`):** **$100\text{ ms}$** $\rightarrow$ `EXIT`.
- **Cálculo aritmético de los valores reportados (`uint32_t` little-endian):**
  - `JID 1` (`PLANI_LARGO.bin`: `peso=2, entrada=3`, producto $= 6$):
    - Reporte 1 (tras 20 sumas): $20 \times 6 = 120 = \text{0x00000078} \Rightarrow$ **`78 00 00 00`**.
    - Reporte 2 (tras 40 sumas): $40 \times 6 = 240 = \text{0x000000F0} \Rightarrow$ **`F0 00 00 00`**.
  - `JID 2` (`PLANI_CORTO_1.bin`: `peso=1, entrada=1`, producto $= 1$):
    - Reporte 1 (tras 2 sumas): $2 \Rightarrow$ **`02 00 00 00`** | Reporte 2 (tras 4 sumas): $4 \Rightarrow$ **`04 00 00 00`**.
  - `JID 3` (`PLANI_CORTO_2.bin`: `peso=1, entrada=3`, producto $= 3$):
    - Reporte 1 (tras 2 sumas): $6 \Rightarrow$ **`06 00 00 00`** | Reporte 2 (tras 4 sumas): $12 = \text{0x0C} \Rightarrow$ **`0C 00 00 00`**.

---

### 1.2 Corrida A: `FIFO`

- **Efecto observado:** *Efecto convoy*. Aunque `JID 2` y `JID 3` solo necesitan $\sim 1.1\text{ s}$ por bucle, esperan detrás de las dos ráfagas de $\sim 9.2\text{ s}$ de `JID 1` porque `JID 1` siempre ingresa primero a `READY`.
- **Secuencia exacta `READY → EXEC` (16 despachos):** `0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3`.
- **Orden de finalización (`EXIT`):** **`JID 0` (200 ms) → `JID 1` (25 600 ms) → `JID 2` (25 700 ms) → `JID 3` (25 800 ms)** *(en `PDF 2x`: ~51.6 s)*.

#### Diagrama de Gantt — `01_planificacion (FIFO)` (escala: 1 carácter $\approx 0.5\text{ s}$)

```text
Tiempo (s)  0   2   4   6   8   10  12  14  16  18  20  22  24  26
            |---|---|---|---|---|---|---|---|---|---|---|---|---|
JID 0 (Ini) █
JID 1 (Lar) ·█▒█▓▓███████████████████▓····██████████████████▓··█   EXIT 25.6s
JID 2 (Co1) ··█▒█·▓▓·················██▓····················██▓·█  EXIT 25.7s
JID 3 (Co2) ···█▒█··▓▓·················██▓····················██▓█ EXIT 25.8s
Loader FIFO    [J1][J2][J3]
```

#### `reportes.log` esperado en `FIFO`
```text
## (1) - 78 00 00 00 
## (2) - 02 00 00 00 
## (3) - 06 00 00 00 
## (1) - F0 00 00 00 
## (2) - 04 00 00 00 
## (3) - 0C 00 00 00 
```

---

### 1.3 Corrida B: `Round Robin (RR)` (`RR_QUANTUM = 2000 ms`)

- **Detalle clave del ciclo de instrucción:** `Check Interrupt` se evalúa **al terminar la instrucción en curso**. Como en el bucle de entrenamiento `FORWARD` dura $350\text{ ms}$, cuando el reloj alcanza `2000 ms` en medio de una iteración (p. ej. a los $2250\text{ ms} = 5\text{ iteraciones completas}$), el Core termina esa instrucción y desaloja limpiamente con `FIN_QUANTUM`.
- **Efecto observado:** `JID 1` es desalojado 4 veces durante su primer bucle; en esas ventanas `JID 2` y `JID 3` completan **ambos** reportes (`< 2000 ms` por ráfaga, nunca agotan quantum) y finalizan en $t \approx 14.0\text{ s}$, casi a mitad de corrida. Luego `JID 1` queda solo en el sistema ejecutando quantums consecutivos hasta $t \approx 25.9\text{ s}$.
- **Orden de finalización (`EXIT`):** **`JID 0` (200 ms) → `JID 2` (13 950 ms) → `JID 3` (14 050 ms) → `JID 1` (25 900 ms)**.

#### Diagrama de Gantt — `01_planificacion (RR)` (escala: 1 carácter $\approx 0.5\text{ s}$)

```text
Tiempo (s)  0   2   4   6   8   10  12  14  16  18  20  22  24  26
            |---|---|---|---|---|---|---|---|---|---|---|---|---|
JID 0 (Ini) █
JID 1 (Lar) ·█▒█▓▓████····████····████··█████▓██████████████████▓█ EXIT 25.9s
JID 2 (Co1) ··█▒█·▓▓··██▓·····██▓·····█                            EXIT 13.95s
JID 3 (Co2) ···█▒█··▓▓··██▓·····██▓····█                           EXIT 14.05s
Desalojos Q           ^       ^       ^     ^    ^   ^   ^   ^   (8 desalojos Q a JID 1)
```

#### `reportes.log` esperado en `RR`
```text
## (2) - 02 00 00 00 
## (3) - 06 00 00 00 
## (2) - 04 00 00 00 
## (3) - 0C 00 00 00 
## (1) - 78 00 00 00 
## (1) - F0 00 00 00 
```

---

### 1.4 Corrida C: `HRRN` (`ESTIMACION_INICIAL = 500 ms`, `HRRN_ALFA = 0.5`)

- **Fórmulas aplicadas:** $S_{n+1} = 0.5 \cdot T_{\text{real}} + 0.5 \cdot S_n$ y $R = 1 + \frac{W}{S}$.
- **Evolución analítica de decisiones clave:**
  1. Hasta $t = 2700\text{ ms}$, `JID 1` termina primero su `LOAD_BATCH` y entra solo a `READY`, por lo que ejecuta completo su **primer bucle largo** ($2700 \to 11950\text{ ms}$, $T_{\text{real}} = 9250\text{ ms}$). Al bloquearse en `REPORT 1`, su estimación salta de $287.5\text{ ms}$ a **$S = 4768.75\text{ ms}$**.
  2. En $t = 11950\text{ ms}$, `JID 2` ($W = 8200, S = 287.5 \Rightarrow R = 29.52$) y `JID 3` ($W = 7150, S = 287.5 \Rightarrow R = 25.87$) tienen prioridades enormes y ejecutan su primer bucle. *(Nota de concurrencia real: como `JID 2` y `JID 3` son simétricos, unos pocos ms de jitter en la ráfaga previa pueden invertir el desempate entre `JID 2` y `JID 3`, lo cual es 100% válido).*
  3. En $t = 14250\text{ ms}$, aunque **`JID 1` volvió a `READY` antes** ($t = 12000\text{ ms}$, $W = 2250$), su $S = 4768.8$ le da $R = 1.47$, mientras `JID 2` ($W = 1100, S = 718.8$) tiene **$R = 2.53$**: **`JID 2` y luego `JID 3` ejecutan su segunda ráfaga antes que `JID 1`**, tal como exige el documento de pruebas.
  4. **Fenómeno de *aging* en $t = 16450\text{ ms}$:** `JID 2` ya hizo `EXIT`; `JID 3` acaba de salir de su segundo `REPORT` hace apenas $50\text{ ms}$ ($W = 50, S = 884.4 \Rightarrow R = 1.06$), mientras `JID 1` lleva $4450\text{ ms}$ esperando ($R = 1 + 4450 / 4768.8 = 1.93 > 1.06$). `JID 1` toma el Core para su segunda ráfaga larga, pero al bloquearse en su segundo `REPORT` ($t = 25600\text{ ms}$), `JID 3` ejecuta `FREE + EXIT` antes que `JID 1`.
- **Orden de finalización (`EXIT`):** **`JID 0` → `JID 2` (o `3`) → `JID 3` (o `2`) → `JID 1`**.

| Instante $t$ (ms) | Candidatos en `READY` $(W,\ S,\ R)$ | Ganador despachado |
| ---: | :--- | :--- |
| `200` | `J1`(150, 500.0, **1.30**) \| `J2`(100, 500.0, 1.20) \| `J3`(50, 500.0, 1.10) | **JID 1** |
| `11 950` | `J2`(8200, 287.5, **29.52**) \| `J3`(7150, 287.5, 25.87) | **JID 2** *(empate técnico con J3 en real)* |
| `13 100` | `J3`(8300, 287.5, **29.87**) \| `J1`(1100, 4768.8, 1.23) | **JID 3** |
| `14 250` | `J1`(2250, 4768.8, 1.47) \| `J2`(1100, 718.8, **2.53**) | **JID 2** *(supera a J1 pese a menor W)* |
| `15 300` | `J1`(3300, 4768.8, 1.69) \| `J3`(1000, 718.8, **2.39**) | **JID 3** *(supera a J1 pese a menor W)* |
| `16 350` | `J1`(4350, 4768.8, 1.91) \| `J2`(1000, 884.4, **2.13**) | **JID 2** *(ejecuta `FREE+EXIT`)* |
| `16 450` | `J1`(4450, 4768.8, **1.93**) \| `J3`(50, 884.4, 1.06) | **JID 1** *(aging de HRRN en acción)* |

#### Diagrama de Gantt — `01_planificacion (HRRN)` (escala: 1 carácter $\approx 0.5\text{ s}$)

```text
Tiempo (s)  0   2   4   6   8   10  12  14  16  18  20  22  24  26
            |---|---|---|---|---|---|---|---|---|---|---|---|---|
JID 0 (Ini) █
JID 1 (Lar) ·█▒█▓▓███████████████████▓········██████████████████▓█ EXIT 25.8s
JID 2 (Co1) ··█▒█·▓▓·················██▓··██▓·█                    EXIT 16.45s
JID 3 (Co2) ···█▒█··▓▓·················██▓··██▓·················█  EXIT 25.7s
```

#### `reportes.log` esperado en `HRRN`
```text
## (1) - 78 00 00 00 
## (2) - 02 00 00 00 
## (3) - 06 00 00 00 
## (2) - 04 00 00 00 
## (3) - 0C 00 00 00 
## (1) - F0 00 00 00 
```
*(Nota: las parejas `(2)` y `(3)` intermedias pueden aparecer como `3, 2, 3, 2` si `JID 3` gana el desempate tras la ráfaga larga de `JID 1`).*

#### Comparativa visual de tiempos de retorno (Turnaround) en Prueba 01 (`Repo 1x`, en segundos)

```mermaid
xychart-beta
    title "Turnaround teórico por Job según Algoritmo (segundos, escala 1x)"
    x-axis ["JID 1 (Largo)", "JID 2 (Corto 1)", "JID 3 (Corto 2)"]
    y-axis "Tiempo total (s)" 0 --> 28
    bar [25.55, 25.60, 25.65]
    bar [25.85, 13.85, 13.90]
    bar [25.75, 16.35, 25.55]
```
*(Barras por grupo: 1ª = FIFO, 2ª = RR, 3ª = HRRN).*

---

## 2. Prueba `02_memoria` (LRU vs. CLOCK-M — 2 Cores)

### 2.1 Configuración y mapa de páginas por Job

- **Recursos y retardos (`Repo 1x`):** `2 Cores` en paralelo, `ALGORITMO_PLANIFICACION = RR` (`RR_QUANTUM = 500 ms`), `GRADO_MULTIPROGRAMACION = 3`, `TAM_MEMORIA = 512 B` (**16 marcos físicos** de `32 B`), `TAM_OFFLOAD = 2048 B` (`64` bloques), `T_mem = 10 ms`, `T_off = 100 ms`, `T_load = 250 ms`. *(En `PDF 2x`: todos los ms valen el doble).*
- **Jobs:** `JID 0` (`MEMORIA.asm`, crea `MEM_A.asm` = `JID 1` y `MEM_B.asm` = `JID 2`, y hace `EXIT`).
- **Mapa de memoria lógica de `JID 1` y `JID 2` (`ALLOC P0 320` = 10 páginas de 32 B cada uno = 20 páginas totales > 16 marcos):**

| Bytes lógicos | Páginas | Rol en el entrenamiento (3 épocas $\times$ 16 elementos `uint32_t`) | Lectura / Escritura |
| :--- | :---: | :--- | :--- |
| `0 .. 63` | **Págs. `0, 1`** | `Pesos` (16 `uint32_t`, cargados en `LOAD_BATCH` inicial) | Escritas en `LOAD_BATCH` y `UPDATE`; leídas en `FORWARD`, `BACKWARD`, `UPDATE`, `REPORT` |
| `64 .. 127` | **Págs. `2, 3`** | `Estado` (16 ceros iniciales en `LOAD_BATCH` del modelo) | Escritas en `LOAD_BATCH` y `UPDATE`; leídas en `UPDATE` y `REPORT` |
| `128 .. 191` | **Págs. `4, 5`** | `Lote / Entradas` (16 `uint32_t`, cargados en 2º `LOAD_BATCH`) | Escritas **una sola vez** en `LOAD_BATCH`; luego **solo leídas** (`M=0`) en `FORWARD` |
| `192 .. 255` | **Págs. `6, 7`** | `Activaciones` (salida de `FORWARD`, entrada de `BACKWARD`) | Escritas (`M=1`) en `FORWARD`; leídas en `BACKWARD` |
| `256 .. 319` | **Págs. `8, 9`** | `Gradientes` (salida de `BACKWARD`, entrada de `UPDATE`) | Escritas (`M=1`) en `BACKWARD`; leídas en `UPDATE` |

### 2.2 Análisis teórico exacto de Paginación: `LRU` vs. `CLOCK-M`

Como `JID 1` (en Core 1) y `JID 2` (en Core 2) avanzan en paralelo ejecutando las mismas fases sobre `20` páginas totales con solo `16` marcos en RAM, en cada cambio de fase (`FORWARD` $\to$ `BACKWARD` $\to$ `UPDATE`) faltan exactamente **4 páginas** ($20 - 16 = 4$, 2 de cada Job):

| Métrica teórica (simulación simétrica 2 Cores) | `LRU` | `CLOCK-M` | Explicación técnica de la diferencia |
| :--- | :---: | :---: | :--- |
| **Instrucciones base sin reintentos** | `946` c/u | `946` c/u | `48 FORWARD` + `48 BACKWARD` + `48 UPDATE` + control + syscalls |
| **Page Faults totales (`Subidas a Memoria`)** | **`48`** (`24` + `24`) | **`55 – 60`** (~`28–30` c/u) | En acceso cíclico de barrido, **LRU** desaloja siempre las 4 páginas de la fase más lejana (óptimo para este patrón: 10 iniciales + 7 reemplazos $\times 2$ épocas + ... = 24 PF/Job). En **CLOCK-M**, el barrido deja `U=1` en páginas recién usadas y la aguja a veces elige una página que se necesitará en la sub-fase siguiente. |
| **Fetches totales por Job (`946 + PF`)** | **`970`** c/u | **`~971 – 977`** c/u | Cada Page Fault aborta la instrucción sin incrementar `PC`, sumando 1 Fetch al reintentar. |
| **Reemplazos totales (`Subidas - 16`)** | **`32`** | **`39 – 44`** | Los primeros 16 Page Faults llenan los 16 marcos libres; todo PF posterior reemplaza. |
| **Bajadas al Offload (víctimas con `M=1`)** | **`24`** | **`30 – 35`** | En **LRU**, de los 32 reemplazos, **8 víctimas son las páginas `4` y `5` (`Lote`) en las épocas 2 y 3**, que tras su primera bajada solo fueron **leídas** (`M=0`), ahorrando 8 escrituras a disco ($32 - 8 = 24$). |
| **Tiempo teórico puro (`Repo 1x` / `PDF 2x`)** | **~29 s** / *(~58 s + IPC $\approx$ 90 s)* | **~32 s** / *(~64 s + IPC $\approx$ 120 s)* | Base CPU-MMU: $2012 \cdot T_{\text{mem}} = 20.12\text{ s}$ en paralelo + serialización de `m_offload_file` en Page Faults ($48\text{ subidas} + 24\text{ bajadas} = 72 \times 100\text{ ms} = 7.2\text{ s}$ en LRU; $\sim 9.1\text{ s}$ en CLOCK-M). |

> [!TIP]
> **Por qué `LRU` da exactamente 48 subidas / 32 reemplazos / 24 bajadas:**
> - Carga inicial + Época 1: `LOAD_BATCH` carga págs. `0..5` (12 marcos entre ambos Jobs); `FORWARD` carga págs. `6,7` (llena los 16 marcos, **0 reemplazos**); `BACKWARD` pide págs. `8,9` (desaloja las 4 más viejas: págs. `2,3` con `M=1` de `LOAD_BATCH` $\to$ **4 reemplazos, 4 bajadas**); `UPDATE` pide págs. `2,3` (desaloja págs. `4,5` con `M=1` del `LOAD_BATCH` $\to$ **4 reemplazos, 4 bajadas**).
> - Épocas 2 y 3 (ciclo estacionario, 6 fases $\times$ 4 PF = 24 PF): en cada época, `FORWARD` pide `4,5` (desaloja `6,7` sucias $\to$ 4 bajadas), `BACKWARD` pide `6,7` (desaloja **`4,5` limpias `M=0` $\to$ 0 bajadas**), `UPDATE` pide `8,9` o `2,3` (desaloja sucias $\to$ 4 bajadas).
> - `REPORT` final (`0..3`): ya están residentes tras `UPDATE` (**0 PF**).
> - **Total exacto:** $16\text{ libres} + 32\text{ reemplazos} = \mathbf{48\text{ subidas}}$, y $32 - (4 + 4)\text{ limpias} = \mathbf{24\text{ bajadas al Offload}}$.

#### Diagrama de Gantt — `02_memoria` (2 Cores concurrentes, escala `Repo 1x`)

```text
Tiempo (s)   0    3    6    9    12   15   18   21   24   27   30
             |----|----|----|----|----|----|----|----|----|----|
JID 0 (C1)   █ (EXIT ~0.05s)
JID 1 (C1/2) ·▒▓▒▓██▒███▒████▒███▒████▒███▒████▒███▒████▒████▓█  EXIT ~29s (LRU) / ~32s (CLOCK-M)
JID 2 (C2/1) ·▒▓▒▓██▒███▒████▒███▒████▒███▒████▒███▒████▒████▓█  EXIT ~29s (LRU) / ~32s (CLOCK-M)
              |---| |--- Época 1 ---|--- Época 2 ---|--- Época 3 ---|
             LOADx2  FWD -> BWD -> UPD (x3 épocas, RR Quantum=500ms) + REPORT
```

#### `reportes.log` esperado (idéntico en `LRU` y `CLOCK-M`; el orden entre `(1)` y `(2)` puede invertirse por concurrencia)
```text
## (1) - FB 53 B6 D4 7D 80 6A 30 04 FA 4A 2A A3 01 07 BC 56 71 87 1B 22 B8 19 06 C3 B7 CB 2E 73 50 4C 41 62 40 F1 E1 3C 54 75 B9 6B E1 57 F1 E2 C5 8C 10 1D C8 23 0C 82 47 06 D7 DA A2 B4 00 14 7B 26 44 22 1F 41 5B 2C 28 99 21 C5 60 3A 2D 6B 1A C2 7A 9A E2 59 05 BD B3 53 40 77 84 31 0A 33 11 9B 09 2D BB 87 35 2C BF ED 77 3D 67 DC 2A C8 1D 43 4F 89 9A 07 71 D5 C5 58 4E D2 1A D7 6F EB C0 BE 17 
## (2) - B1 0C BE FF 79 3A 04 07 12 C6 D6 97 AD 4B E9 BA 4D A5 C4 E0 72 43 87 13 AC 9D 82 07 93 0B 5C D9 03 BD 59 61 87 2C 7F 09 F0 34 35 FB DE 48 85 0A 4F 3A 9B C7 59 36 17 0C ED 5D DD 09 BE C6 EB 3F B9 B8 BE 5E 1F 4A D5 5A 39 80 20 70 E1 3A EE 5E E6 38 3F 31 05 68 16 43 D9 89 97 69 D7 68 37 2F 5A F9 55 10 A9 50 34 49 39 69 97 0C 59 28 75 6D C2 9A ED 4A FA 9F CE 1E 96 15 9C 5C 76 C6 51 22 
```

---

## 3. Prueba `03_servicios` (Colas FIFO Independientes y Page Locking — 2 Cores)

### 3.1 Configuración y trazado de memoria con cruce de páginas

- **Configuración:** `2 Cores`, `ALGORITMO_PLANIFICACION = FIFO`, `GRADO_MULTIPROGRAMACION = 4`, `TAM_MEMORIA = 512 B` (`16` marcos de `32 B`), `T_mem = 50 ms`, `T_off = 250 ms`, `T_load = 4000 ms`.
- **Jobs:** `JID 0` (`SERVICIOS.asm`) crea `SERV_1.asm` (`JID 1`), `SERV_2.asm` (`JID 2`), `SERV_3.asm` (`JID 3`) y termina (`200 ms`).
- **Geometría de páginas en `SERV_1..3` (`ALLOC P0 128` = 4 páginas de 32 B por Job = 12 marcos totales $\le 16$, **0 reemplazos**):**
  - `LOAD_BATCH SERV_k.bin` escribe **96 B** desde `dir_logica = 20` hasta `115`, cruzando las **4 páginas** del Job:
    - Pág. `0`: offset `20..31` (`12 B`) | Pág. `1`: `32..63` (`32 B`) | Pág. `2`: `64..95` (`32 B`) | Pág. `3`: `96..115` (`20 B`).
    - Al traducir `LOAD_BATCH`, el Core sufre **4 Page Faults secuenciales** por Job (`12` subidas en total, `13 base + 4 reintentos = 17 fetches` por Job). Cuando las 4 están en RAM, quedan **lockeadas** durante todo el `LOAD_BATCH`.
  - `LABEL` escribe **8 B** en `dir_logica = 116..123` (Pág. `3`, ya residente $\Rightarrow$ `0 PF`, lockea Pág. `3` mientras espera teclado humano: `PERRO001` = `50 45 52 52 4F 30 30 31`, `GATO0002` = `47 41 54 4F 30 30 30 32`, `LORO0003` = `4C 4F 52 4F 30 30 30 33`).
  - `REPORT` lee **104 B** desde `dir_logica = 20..123` (las 4 páginas: `12 + 32 + 32 + 28 = 104 B`), concatenando los 96 B del lote con los 8 B de la etiqueta.

### 3.2 Línea de tiempo teórica y paralelismo entre `Loader` y `Labeler`

La consigna indica: *"Antes de ingresar cada texto, esperar a que el Loader atienda a otro Job"*. Como cada `LOAD_BATCH` tarda $4\,000 + 50 = 4\,050\text{ ms}$ en la cola FIFO única del `Loader`:
1. $t \approx 0.2 \to 2.5\text{ s}$: Los 2 Cores resuelven intercaladamente los 12 Page Faults iniciales (`JID 1`, `JID 2`, `JID 3` quedan encolados en `cola_loader` en orden `1 → 2 → 3`).
2. $t \approx 2.2 \to 6.25\text{ s}$: **`Loader` atiende `JID 1`**. En $t \approx 6.25\text{ s}$, `Loader` pasa a atender **`JID 2`**, mientras `JID 1` toma un Core libre y pide **`LABEL` (`Ingrese 8 caracteres:`)**.
3. **Solapamiento clave verificado:** mientras `Labeler` está bloqueado esperando que el humano escriba `PERRO001` (ej. en $t \approx 8.5\text{ s}$), **`Loader` NO se frena** y sigue procesando `JID 2` ($6.25 \to 10.30\text{ s}$) y luego `JID 3` ($10.30 \to 14.35\text{ s}$).
4. Apenas se ingresa `PERRO001`, `JID 1` ejecuta `REPORT` (`Logger`), `FREE` y `EXIT` (~$9.0\text{ s}$). Análogamente `JID 2` con `GATO0002` (~$13.0\text{ s}$) y `JID 3` con `LORO0003` (~$16.5\text{ s}$).

#### Diagrama de Gantt — `03_servicios` (escala: 1 carácter $\approx 0.5\text{ s}$)

```text
Tiempo (s)    0   2   4   6   8   10  12  14  16  18
              |---|---|---|---|---|---|---|---|---|
JID 0         █
JID 1 (SERV1) ·█▒█▒█▒█▒▓▓▓▓▓▓▓▓█▓▓▓▓█▓█               EXIT ~9.0s  (PERRO001)
JID 2 (SERV2) ·█▒█▒█▒█▒········▓▓▓▓▓▓▓▓█▓▓▓▓█▓█       EXIT ~13.0s (GATO0002)
JID 3 (SERV3) ··█▒█▒█▒█▒···············▓▓▓▓▓▓▓▓█▓▓█▓█ EXIT ~16.5s (LORO0003)
Hilo Loader            [---J1---][---J2---][---J3---] (4.05s c/u, sin frenarse por teclado)
Hilo Labeler                    [--J1--]  [--J2--][J3]
```

#### `reportes.log` esperado en `03_servicios`
```text
## (1) - 4C 4F 54 45 2D 31 2D 10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D 1E 1F 20 21 22 23 24 25 26 27 28 29 2A 2B 2C 2D 2E 2F 30 31 32 33 34 35 36 37 38 39 3A 3B 3C 3D 3E 3F 40 41 42 43 44 45 46 47 48 49 4A 4B 4C 4D 4E 4F 50 51 52 53 54 55 56 57 58 59 5A 5B 5C 5D 5E 5F 60 61 62 63 64 65 66 67 68 50 45 52 52 4F 30 30 31 
## (2) - 4C 4F 54 45 2D 32 2D 20 21 22 23 24 25 26 27 28 29 2A 2B 2C 2D 2E 2F 30 31 32 33 34 35 36 37 38 39 3A 3B 3C 3D 3E 3F 40 41 42 43 44 45 46 47 48 49 4A 4B 4C 4D 4E 4F 50 51 52 53 54 55 56 57 58 59 5A 5B 5C 5D 5E 5F 60 61 62 63 64 65 66 67 68 69 6A 6B 6C 6D 6E 6F 70 71 72 73 74 75 76 77 78 47 41 54 4F 30 30 30 32 
## (3) - 4C 4F 54 45 2D 33 2D 30 31 32 33 34 35 36 37 38 39 3A 3B 3C 3D 3E 3F 40 41 42 43 44 45 46 47 48 49 4A 4B 4C 4D 4E 4F 50 51 52 53 54 55 56 57 58 59 5A 5B 5C 5D 5E 5F 60 61 62 63 64 65 66 67 68 69 6A 6B 6C 6D 6E 6F 70 71 72 73 74 75 76 77 78 79 7A 7B 7C 7D 7E 7F 80 81 82 83 84 85 86 87 88 4C 4F 52 4F 30 30 30 33 
```

---

## 4. Prueba `04_storage` (Checkpoints y Límites del Filesystem — 1 Core, `GRADO = 1`)

Con `GRADO_MULTIPROGRAMACION = 1` y `FIFO`, aunque un Job ejecute `INIT_JOB` antes de terminar, el hijo permanece en **`NEW`** hasta que el padre pasa a **`EXIT`** y libera el semáforo de multiprogramación (**ejecución estrictamente secuencial** `JID 0 → JID 1 → JID 2`).

### 4.1 Sub-escenario A: `checkpoints` (`ST_ENTRENAR → ST_CONTINUAR → ST_LIMPIEZA`)

- **Geometría de `storage.dat`:** `CANT_BLOQUES = 64`, `TAM_BLOQUE = 64 B` (`4096 B` totales):
  - Bloque `0`: Superbloque (`FAT32_TRAIN`) | Bloques `1..4` (`4` bloques): FAT | Bloque `5` (`1` bloque): Directorio (**`2` entradas máximas** de 32 B) | Bloques `6..63` (`58` bloques): Datos.
- **Retardos (`Repo 1x`):** `T_mem = 5 ms`, `T_off = 100 ms`, `T_load = 250 ms`, `T_blk = 50 ms`, `T_com = 250 ms`.
- **Secuencia teórica paso a paso:**
  1. **`JID 0` (`ST_ENTRENAR.asm` — ~8.5 s):** reserva `320 B` (`5` páginas de `64 B` $\Rightarrow 5\text{ PF} = 500\text{ ms}$), carga `ST_MODELO.bin` (`128 B`) y `ST_LOTE_1.bin` (`64 B`), entrena **2 épocas** (`32 FORWARD`, `32 BACKWARD`, `32 UPDATE`; CPU-MMU $\approx 6740\text{ ms}$), emite **`REPORT` #1** (`128 B`), ejecuta `SAVE_CHECKPOINT modelo_st` (`128 B` = `2` bloques: cadena `6 → 7 → EOF`, costo Storage $= 250 + (2+4+1)\times 50 = 600\text{ ms}$), lanza `INIT_JOB ST_CONTINUAR.asm` (`JID 1` queda en `NEW`), hace `FREE` y **`EXIT` normal**.
  2. **`JID 1` (`ST_CONTINUAR.asm` — ~8.3 s):** pasa `NEW → READY → EXEC`, reserva `320 B` (`5 PF`), ejecuta **`LOAD_CHECKPOINT modelo_st`** (`128 B` desde bloques `6, 7`, $2 \times 50 = 100\text{ ms}$, recuperando los pesos entrenados por `JID 0`), carga `ST_LOTE_2.bin` (`64 B`), entrena 2 épocas adicionales, emite **`REPORT` #2** (`128 B`), **sobrescribe** `SAVE_CHECKPOINT modelo_st` (`128 B`, reutilizando bloques `6 → 7 → EOF`), lanza `INIT_JOB ST_LIMPIEZA.asm` (`JID 2` en `NEW`), hace `FREE` y **`EXIT` normal**.
  3. **`JID 2` (`ST_LIMPIEZA.asm` — ~1.0 s):** reserva `128 B` (`2 PF`), ejecuta `LOAD_CHECKPOINT modelo_st` (`128 B`), emite **`REPORT` #3** (**idéntico byte a byte al `REPORT` #2** de `JID 1`), ejecuta `DELETE_CHECKPOINT modelo_st` (**éxito**: libera entrada 0 y bloques `6, 7`, $250 + 5\times 50 = 500\text{ ms}$), ejecuta un **segundo `DELETE_CHECKPOINT modelo_st`** (**inexistente**: Storage responde error, Planificador loguea warning y **el Job continúa vivo**), y finalmente ejecuta **`LOAD_CHECKPOINT modelo_st`** (**inexistente**: Planificador **finaliza el Job en `EXIT` con motivo de error** antes de llegar a `PC 7 REPORT`, `FREE` y `EXIT`).
- **Resultado de `LS` al finalizar y tras reiniciar Storage:** **directorio vacío** (`0` checkpoints activos, `58/58` bloques de datos libres).

#### Diagrama de Gantt — `04_storage (checkpoints)` (escala `Repo 1x`: 1 carácter $\approx 0.5\text{ s}$)

```text
Tiempo (s)         0   2   4   6   8   10  12  14  16  18
                   |---|---|---|---|---|---|---|---|---|
JID 0 (ENTRENAR)   ▒▓▒▓████████████▓▓█                     EXIT ~8.5s  (SAVE modelo_st)
JID 1 (CONTINUAR)                  ·▒▓▒▓████████████▓▓█    EXIT ~16.8s (LOAD + SAVE modelo_st)
JID 2 (LIMPIEZA)                                   ···▒▓▓█ EXIT ~17.8s (DEL ok, DEL warn, LOAD err->EXIT)
```

#### `reportes.log` esperado en `04_storage (checkpoints)` (3 líneas; `(1)` y `(2)` idénticas)
```text
## (0) - 31 5D C9 16 0D B6 76 6A AB 52 68 08 9C 26 62 26 96 29 7C 0A 82 F9 83 31 56 FC 5A 5B 09 33 17 67 75 CD B9 7B 19 B0 8F 5A C2 9D A2 55 62 5E 75 4A 1F E6 41 45 22 2F 89 10 8D 06 E0 09 8B 9B 53 28 2D 88 3E 69 71 2F 91 15 A9 86 9F 77 8C 99 A5 59 21 28 8B 75 58 15 83 4E 6B F8 AB 24 A7 B7 EF 18 FF F5 4C 04 F9 3E 76 25 7F 95 62 2A 8F B7 8E 35 70 53 C1 3A 9C FB 78 6F AB 66 21 76 86 F1 AC 57 
## (1) - F7 A6 8D D8 4C F0 51 28 66 16 6D 8D 12 F8 03 B6 28 91 E4 7D CD B9 C4 D3 E6 F3 93 F7 64 45 AC F0 46 0E 44 08 72 B9 C8 B6 47 88 71 F7 2D 75 DF A9 8C 16 C8 AE 0A 3D 10 77 93 44 7F A0 B3 E7 48 B9 90 6E F6 39 6D 0F C1 40 CE 65 EA 1D 72 64 E3 53 96 3A 8C 36 A2 D7 26 3A F5 AB 57 03 F1 90 3B 72 5A 72 7D 4C ED 8E 7E 26 8C A7 08 2D 16 CE 0C 37 1A DF A4 43 08 28 8F 5E 04 6F 90 38 DB 9B 4F 3E 
## (2) - F7 A6 8D D8 4C F0 51 28 66 16 6D 8D 12 F8 03 B6 28 91 E4 7D CD B9 C4 D3 E6 F3 93 F7 64 45 AC F0 46 0E 44 08 72 B9 C8 B6 47 88 71 F7 2D 75 DF A9 8C 16 C8 AE 0A 3D 10 77 93 44 7F A0 B3 E7 48 B9 90 6E F6 39 6D 0F C1 40 CE 65 EA 1D 72 64 E3 53 96 3A 8C 36 A2 D7 26 3A F5 AB 57 03 F1 90 3B 72 5A 72 7D 4C ED 8E 7E 26 8C A7 08 2D 16 CE 0C 37 1A DF A4 43 08 28 8F 5E 04 6F 90 38 DB 9B 4F 3E 
```

---

### 4.2 Sub-escenario B: `fs_lleno` (`FS_A → FS_B → FS_C`)

- **Geometría exacta de `storage.dat`:** `CANT_BLOQUES = 32`, `TAM_BLOQUE = 64 B` (`2048 B` totales):
  - Bloque `0`: Superbloque (`FAT_RESERVADO`)
  - Bloques `1..2` (`2` bloques, $\lceil 32 \times 4 / 64 \rceil = 2$): Tabla FAT (`FAT_RESERVADO`)
  - Bloques `3..4` (`2` bloques): Directorio Raíz $\Rightarrow (2 \times 64) / 32 =$ **exactamente `4` entradas máximas** (`índices 0..3`)
  - Bloques `5..31`: **exactamente `27` bloques de datos disponibles** (`1728 B` máximos de datos).
- **Retardos (`Repo 1x`):** `T_mem = 10 ms`, `T_off = 100 ms`, `T_load = 250 ms`, `T_blk = 25 ms`, `T_com = 100 ms`.

#### Traza exacta de entradas de Directorio y Bloques FAT

| Paso | Job / Instrucción | Tamaño / Bloques | Entradas Dir usadas (`máx 4`) | Bloques Datos usados (`máx 27`) | Resultado teórico |
| :---: | :--- | :---: | :---: | :---: | :--- |
| 1 | `J0` (`FS_A`): `SAVE ck_1..ck_4` | $4 \times 64\text{ B}$ ($4 \times 1$) | **`4 / 4`** (`ck_1..4`) | `4 / 27` (bloques `5,6,7,8`) | **OK** (directorio queda al 100%) |
| 2 | `J0`: `DELETE ck_no_existe` | — | `4 / 4` | `4 / 27` | **Warning** (inexistente; `J0` **no** muere) |
| 3 | `J0`: `INIT_JOB FS_B` + `SAVE ck_5` | `64 B` (`1` blq) | intenta `5 / 4` | hay `23` libres, pero no hay entrada | **ERROR `Directorio lleno` $\rightarrow$ `J0` pasa a `EXIT`** (no ejecuta `REPORT`) |
| 4 | `J1` (`FS_B`): `DELETE ck_2`, `DELETE ck_3` | libera `2` blqs | **`2 / 4`** (`ck_1, ck_4`) | **`2 / 27`** (quedan `5, 8`; libres `25`) | **OK** (libera entradas 1 y 2 y bloques `6, 7`) |
| 5 | `J1`: `SAVE ck_grande` (`1472 B`) | `23` bloques | `3 / 4` (`+ck_grande`) | **`25 / 27`** (`5,8` + `6,7,9..29`) | **OK** (quedan `2` bloques libres: `30, 31`) |
| 6 | `J1`: `SAVE ck_grande` (`128 B`, **sobrescritura menor**) | `2` bloques | `3 / 4` | **`4 / 27`** (`ck_grande` usa `6→7`; **libera `21` bloques**) | **OK** (quedan **`23` bloques libres**: `9..31`) |
| 7 | `J1`: `INIT_JOB FS_C` + `SAVE ck_enorme` (`1600 B`) | pide **`25`** blqs | habría lugar (`4/4`) | pide `25` > **`23` libres** (`4 + 25 = 29 > 27`) | **ERROR `Falta de espacio en FAT` $\rightarrow$ `J1` pasa a `EXIT`** (no ejecuta `REPORT`) |
| 8 | `J2` (`FS_C`): `SAVE ck_otro` (`1472 B`) | pide **`23`** blqs | **`4 / 4`** | **`27 / 27`** (`4 + 23 = 27`, bloques `9..31`) | **OK** (reutiliza los bloques liberados en el paso 6, llenando el 100% exacto del FS) |
| 9 | `J2`: `LOAD ck_otro` + `REPORT 16` + `FREE` + `EXIT` | `16 B` | `4 / 4` | `27 / 27` | **OK $\rightarrow$ único `REPORT` del escenario y `EXIT` normal** |

#### Diagrama de Gantt — `04_storage (fs_lleno)` (duración total teórica `Repo 1x` $\approx 8.9\text{ s}$)

```text
Tiempo (s)    0     1     2     3     4     5     6     7     8     9
              |-----|-----|-----|-----|-----|-----|-----|-----|-----|
JID 0 (FS_A)  ▒▓███████████                                          EXIT ~1.3s (STORAGE_DIRECTORIO_LLENO en ck_5)
JID 1 (FS_B)        ·······▒▒▒▒▒▒▒▒▒▒▒▒▓███████████████████          EXIT ~6.5s (STORAGE_SIN_ESPACIO_FAT en ck_enorme)
JID 2 (FS_C)                       ························▒▒▒▒▒▓███ EXIT ~8.9s (EXIT normal tras REPORT 16B)
```

#### `reportes.log` y `LS` final esperado en `04_storage (fs_lleno)`
```text
## (2) - 00 07 0E 15 1C 23 2A 31 38 3F 46 4D 54 5B 62 69 
```
*(Porque `FS_1600.bin` contiene $(i \cdot 7) \bmod 256$ para $i = 0..15$). En **`LS`** (antes y después de reiniciar Storage) deben figurar exactamente los **4 checkpoints** ocupando **27/27 bloques de datos**: `ck_1` (`64 B`, blq `5`), `ck_4` (`64 B`, blq `8`), `ck_grande` (`128 B`, `2` blqs `6→7`) y `ck_otro` (`1472 B`, `23` blqs `9..31`).*

---

## 5. Prueba `05_journal` (WAL y Recuperación ante `kill -9` — Cortes A y B)

### 5.1 Configuración y ventanas exactas de corte

- **Configuración (`idéntica en Repo y PDF`):** `1 Core`, `FIFO`, `GRADO = 1`, `CANT_BLOQUES = 64`, `TAM_BLOQUE = 64 B` (`4` blqs FAT + `1` blq Dir + `58` blqs Datos), `T_mem = 20 ms`, `T_off = 200 ms`, `T_load = 500 ms`, **`RETARDO_ACCESO_BLOQUE = 500 ms`**, **`RETARDO_COMMIT = 10 000 ms` (10 s)**.
- **Ejecución de `JOURNAL.asm` (`JID 0`):**
  1. `ALLOC P0 512` (`8` páginas de `64 B`) + `LOAD_BATCH VERSION_1.bin` (`512 B` $\Rightarrow 8\text{ PF} = 1.6\text{ s}$ + `Loader` $0.52\text{ s}$).
  2. **Asiento 1 (`SAVE_CHECKPOINT modelo`, `256 B` = 4 bloques `6→7→8→9`):**
     - Escribe `RECORD_STARTED|1` + operaciones en `journal.log` $\rightarrow$ espera **`10.0 s`** (`RETARDO_COMMIT`) $\rightarrow$ escribe `RECORD_COMMITED|1` $\rightarrow$ escribe `4 datos + 4 FAT + 1 Dir = 9 bloques` $\times 500\text{ ms} =$ **`4.5 s`** $\rightarrow$ escribe `RECORD_APPLIED|1` (completa en $t \approx 17.0\text{ s}$).
  3. `LOAD_BATCH VERSION_2.bin` (`512 B`, páginas ya en RAM $\Rightarrow 0\text{ PF}$, `0.52 s`).
  4. **Asiento 2 (`SAVE_CHECKPOINT modelo`, `512 B` = 8 bloques `6..13`):**
     - **Ventana de Corte A (`kill -9` ANTES de `RECORD_COMMITED|2`):** dura **10.0 segundos completos** ($t \approx 17.7\text{ s} \to 27.7\text{ s}$) mientras Storage duerme en `RETARDO_COMMIT` tras loguear las modificaciones del asiento 2. `storage.dat` **aún no fue tocado**.
     - **Ventana de Corte B (`kill -9` DESPUÉS de `RECORD_COMMITED|2` y ANTES de `RECORD_APPLIED|2`):** dura **6.5 segundos completos** ($t \approx 27.7\text{ s} \to 34.2\text{ s}$, correspondientes a $(8\text{ datos} + 4\text{ FAT} + 1\text{ Dir}) \times 500\text{ ms} = 6\,500\text{ ms}$). `storage.dat` queda **parcialmente escrito**.

#### Diagrama de Gantt — `05_journal` (Fase 1 de `JOURNAL.asm` y ventanas de `kill -9`)

```text
Tiempo (s)  0    3    6    9    12   15   18   21   24   27   30   33   36
            |----|----|----|----|----|----|----|----|----|----|----|----|
JID 0       ▒▒▓  [---- Asiento 1 (14.5s) ----]▓[------ Asiento 2 (16.5s) ------]
Storage WAL      |--COMMIT 10s--|--APPLY 4.5s-| |--COMMIT 10s--|--APPLY 6.5s---|
                                                ^              ^               ^
                                                |<- CORTE A -->|<- CORTE B --->|
                                                (sin COMMIT)    (con COMMIT, sin APPLIED)
```

### 5.2 Resultados teóricos tras Crash Recovery

| Verificación | **Corte A** (`kill -9` antes de `COMMIT`) | **Corte B** (`kill -9` entre `COMMIT` y `APPLIED`) |
| :--- | :--- | :--- |
| **Acción del Journal al reiniciar Storage** | Asiento 1 (`COMMIT+APPLIED`) ignorado; **Asiento 2 (sin `COMMIT`) DESCARTADO**. | **Asiento 2 (con `COMMIT` sin `APPLIED`) RE-APLICADO** completo e idempotente (`6.5 s`) + `RECORD_APPLIED\|2`. |
| **Salida de `LS` (1er y 2do reinicio)** | `modelo` — **`256 bytes`** (`4` bloques: `6..9`; `54` libres) | `modelo` — **`512 bytes`** (`8` bloques: `6..13`; `50` libres) |
| **Salida de `CAT modelo 16`** | `56312D424C4F5155452D30302D313131` (`"V1-BLOQUE-00-111"`) | `56322D424C4F5155452D30302D323232` (`"V2-BLOQUE-00-222"`) |
| **`reportes.log` de `JOURNAL_VERIFICAR_A/B.asm`** | Línea 1 (`offset 0..15`): `56 31 2D 42 4C 4F 51 55 45 2D 30 30 2D 31 31 31`<br>Línea 2 (`offset 240..255`): `31 31 31 31 31 31 31 31 31 31 31 31 31 31 31 31` | Línea 1 (`offset 0..15`): `56 32 2D 42 4C 4F 51 55 45 2D 30 30 2D 32 32 32`<br>Línea 2 (`offset 496..511`): `32 32 32 32 32 32 32 32 32 32 32 32 32 32 32 32` |

---

## 6. Prueba `06_estabilidad` (13 Jobs, HRRN, CLOCK-M y Dinámica de 4 Cores)

### 6.1 Configuración, grafo de Jobs y presupuesto de recursos

- **Configuración (`Repo 1x`):** `ALGORITMO_PLANIFICACION = HRRN` (`ESTIMACION_INICIAL = 250 ms`, `HRRN_ALFA = 0.5`), `GRADO_MULTIPROGRAMACION = 4`, `TAM_MEMORIA = 2048 B` (**`64` marcos** de `32 B`), `TAM_OFFLOAD = 4096 B` (`128` bloques), `ALGORITMO_REEMPLAZO = CLOCK-M`, `T_mem = 10 ms`, `T_off = 25 ms`, `T_load = 50 ms`, `T_blk = 5 ms`, `T_com = 25 ms`.
- **Árbol de los 13 Jobs:**
  - **`JID 0` (`ESTABILIDAD.asm`):** lanza las **6 cadenas independientes** `EST_1_1.asm` .. `EST_6_1.asm` (`JIDs 1..6`) y finaliza (`70 ms`).
  - Como `GRADO_MULTIPROGRAMACION = 4`, al terminar `JID 0` entran **4 Jobs a `READY` (`JIDs 1, 2, 3, 4`)** y los otros 2 (`JIDs 5, 6`) esperan en **`NEW`**.
  - Cada `EST_k_1` (`JIDs 1..6`, `1507 fetches` base) reserva `640 B` (**`20` páginas** de `32 B`), carga `EST_CAPA_k_1.bin` (`160 B`) y `EST_ENTRADA_k.bin` (`160 B`), entrena **3 épocas $\times$ (`40 FORWARD` + `40 BACKWARD`)**, reporta `320 B`, guarda `SAVE_CHECKPOINT est_k` (`160 B` = `3` bloques de `64 B`), lanza **`INIT_JOB EST_k_2.asm`** (`JIDs 7..12`), libera sus `640 B` y hace `EXIT`.
  - Cada `EST_k_2` (`JIDs 7..12`, `1506 fetches` base) reserva `640 B` (`20` páginas), carga `EST_CAPA_k_2.bin` (`160 B`) y **`LOAD_CHECKPOINT est_k`** (`160 B`), entrena 3 épocas, reporta `320 B`, sobrescribe `SAVE_CHECKPOINT est_k` (`160 B`) y finaliza.
- **Presión de memoria deliberada:** 4 Jobs simultáneos en multiprogramación requieren $4 \times 20 = \mathbf{80\text{ páginas}}$ sobre **`64` marcos físicos** ($80 > 64$) y `80 / 128` bloques de Offload, forzando **reemplazos globales `CLOCK-M` continuos** sin agotar el Offload.

```mermaid
flowchart LR
    J0["JID 0 (ESTABILIDAD.asm)"] --> J1["JID 1 (EST_1_1)"] -->|"SAVE est_1 + INIT_JOB"| J7["JID 7 (EST_1_2)"]
    J0 --> J2["JID 2 (EST_2_1)"] -->|"SAVE est_2 + INIT_JOB"| J8["JID 8 (EST_2_2)"]
    J0 --> J3["JID 3 (EST_3_1)"] -->|"SAVE est_3 + INIT_JOB"| J9["JID 9 (EST_3_2)"]
    J0 --> J4["JID 4 (EST_4_1)"] -->|"SAVE est_4 + INIT_JOB"| J10["JID 10 (EST_4_2)"]
    J0 --> J5["JID 5 (EST_5_1)"] -->|"SAVE est_5 + INIT_JOB"| J11["JID 11 (EST_5_2)"]
    J0 --> J6["JID 6 (EST_6_1)"] -->|"SAVE est_6 + INIT_JOB"| J12["JID 12 (EST_6_2)"]
```

### 6.2 Tiempos teóricos, dinámica de Cores e invariantes verificables

- **Trabajo teórico por Job de entrenamiento (`Repo 1x`):** $2972 \cdot T_{\text{mem}} = 29.72\text{ s}$ de CPU-MMU pura + `20 PF` iniciales ($0.5\text{ s}$) + reemplazos `CLOCK-M` ($\sim 0.5\text{ s}$) + `Loader`/`Storage` ($\sim 0.2\text{ s}$) $\approx \mathbf{31\text{ s}}$ de tiempo de servicio individual por Job.
- **Trabajo acumulado de los 12 Jobs:** $12 \times 31\text{ s} \approx \mathbf{372\text{ core-segundos}}$:
  - Con **4 Cores activos** (y `GRADO = 4`, 100% de ocupación de los 4 Cores): duración total teórica ideal $\approx 372 / 4 \approx \mathbf{95 - 115\text{ s}}$ *(o el doble si se usa `PDF 2x` o menos Cores promedio)*.
- **Comportamiento ante los 3 eventos dinámicos de Cores:**
  1. **Conectar Core 3 con Jobs en `READY`:** `sem_post(&sem_cores_libres)` despierta inmediatamente a `hilo_corto_plazo`, que selecciona el PCB de mayor Response Ratio HRRN en `READY` y lo despacha a Core 3 sin esperas activas.
  2. **Matar un Core (`kill -9`) en medio de `FORWARD`/`BACKWARD`:** `atender_core` detecta EOF en el socket, recupera el PCB de `cola_exec`, envía `DESLOCKEO_PAGINAS(pid)` a Placa (evitando marcos lockeados huérfanos) y **reencola el PCB a `READY`** desde el contexto previo al último despacho, por lo que otro Core reanuda y completa el Job sin pérdida ni corrupción.
  3. **Reconectar el Core caído (y Core 4):** vuelve a registrarse dinámicamente en `ctx->cores` y retoma despachos hasta completar los **13/13 Jobs**.

#### Diagrama de Gantt Conceptual — `06_estabilidad` (4 slots de multiprogramación sobre 2 → 3 → 2 → 4 Cores)

```text
Tiempo (s)  0     15    30    45    60    75    90    105
            |-----|-----|-----|-----|-----|-----|-----|
Core 1      █[====== J1 ======][====== J5 ======][==== J9 ====]
Core 2      ·[== J2 ==]X (kill -9) -> reconecta: [=== J6 ===][=== J10 ===]
Core 3 (t+)     ·[=== J3 ===][=== J2 (retoma) ==][==== J7 ====][== J11 ==]
Core 4 (t++)                  ·[====== J4 ======][==== J8 ====][== J12 ==]
Cola NEW    [J5, J6] -> entran al salir J1,J3 -> [J7..J12] entran a medida que salen J1..J6
```

### 6.3 Resultados exactos invariantes al finalizar `06_estabilidad`

Sin importar en qué segundo exacto el evaluador conecte o mate un Core, al finalizar los **13 Jobs** (`JID 0`..`12` con motivo `EXIT`) se cumplen **siempre** estos 3 invariantes deterministas:

1. **`INFO` en Placa:** `0 / 64` frames ocupados (`0.00%`), `64` libres, `0` lockeados, `0 / 128` bloques de Offload ocupados, `Cantidad de Jobs actuales: 0` (confirma ausencia total de fugas de marcos/offload tras la caída abrupta del Core).
2. **`LS` en Storage:** exactamente **6 checkpoints** (`est_1`, `est_2`, `est_3`, `est_4`, `est_5`, `est_6`), cada uno de **`160 bytes`** (`3` bloques de `64 B` c/u = **`18` bloques de datos ocupados** en total).
3. **`reportes.log` (exactamente 12 líneas de 320 B = 80 `uint32_t` cada una; el orden de líneas depende del intercalado de Cores, pero el contenido de cada modelo es invariante):**

| Cadena | 1ª Etapa (`EST_k_1`, primeros 12 B `...` últimos 8 B) | 2ª Etapa (`EST_k_2`, primeros 12 B `...` últimos 8 B) |
| :---: | :--- | :--- |
| **Modelo 1** | `1E 00 00 00 B8 00 00 00 C8 00 00 00 ... 47 5F FB FF 13 BF FD FF` | `BE 05 00 00 E6 1E 00 00 06 22 00 00 ... AA 16 2F DE 66 CC 33 EC` |
| **Modelo 2** | `17 01 00 00 43 01 00 00 DD 02 00 00 ... 6B 90 F7 FF 84 51 FC FF` | `9B 1F 00 00 BF 2E 00 00 C8 81 00 00 ... 98 BC 3D FC 80 7F C4 FC` |
| **Modelo 3** | `2C 01 00 00 10 02 00 00 0C 03 00 00 ... 8A 29 F2 FF EA 91 F9 FF` | `EC 13 00 00 EC 76 00 00 84 DE 00 00 ... 77 FD 67 E8 9C 32 19 F0` |
| **Modelo 4** | `CA 02 00 00 41 04 00 00 9B 04 00 00 ... 68 50 F9 FF C0 23 FD FF` | `AC 53 00 00 F5 79 00 00 A0 5B 01 00 ... 74 90 83 ED 08 8C EC F5` |
| **Modelo 5** | `32 00 00 00 72 00 00 00 32 01 00 00 ... E2 24 FA FF C5 B7 FC FF` | `E8 03 00 00 7E 13 00 00 92 32 00 00 ... 63 F3 BD E3 00 CC C3 F2` |
| **Modelo 6** | `A8 00 00 00 26 01 00 00 DA 01 00 00 ... 86 E1 FE FF 5A 94 FF FF` | `88 1D 00 00 48 42 00 00 C2 61 00 00 ... F1 65 B9 E8 95 BA E6 F6` |

---

## 7. Checklist Rápido para Contrastar contra `evidencias_pruebas_finales_completas/`

| Prueba | Qué debe coincidir exactamente | Qué puede variar legítimamente entre corridas reales |
| :--- | :--- | :--- |
| **`01_FIFO`** | Orden `EXIT` `(0,1,2,3)`, orden `reportes.log` `(1,2,3,1,2,3)`, `1 PF/Job`, `5 READY→EXEC/Job`, `137 / 29 / 29 fetches`. | Milisegundos de overhead de sockets/logging sobre la base teórica (`25.8 s` en `1x` / `51.6 s` en `2x`). |
| **`01_RR`** | Orden `EXIT` `(0,2,3,1)`, orden `reportes.log` `(2,3,2,3,1,1)`, `JID 2` y `3` terminan con `5 READY→EXEC` sin agotar quantum; `JID 1` acumula desalojos por quantum. | Cantidad exacta de quantums de `JID 1` puede variar en `+1/+2` si el jitter de red consume parte de la ventana de `2000 ms`. |
| **`01_HRRN`** | `JID 2` y `JID 3` ejecutan su 2ª ráfaga y finalizan **antes** que `JID 1`; `5 READY→EXEC` por Job. | Desempate entre `JID 2` y `JID 3` (ambos simétricos de 29 instrucciones): `(0,2,3,1)` o `(0,3,2,1)`. |
| **`02_LRU` / `CLOCK-M`** | Los 128 B hexadecimales de `JID 1` y `JID 2` idénticos en ambos algoritmos; en `LRU` muy cercano a `48 subidas / 32 reemplazos / 24 bajadas`; `CLOCK-M` con más PF/reemplazos que `LRU`. | Cuál de los dos (`JID 1` o `JID 2`) escribe primero en `reportes.log`, y `±2..4` Page Faults en `CLOCK-M` por el intercalado real de 2 Cores con `RR_QUANTUM=500ms`. |
| **`03_servicios`** | `reportes.log` de `104 B` exactos por Job (`LOTE-k-...` + `PERRO001` / `GATO0002` / `LORO0003`); `Loader` avanza mientras `Labeler` espera teclado; `12 subidas`, `0 reemplazos`. | Tiempos totales según cuánto tardó el operador humano en tipear cada etiqueta. |
| **`04_storage`** | En `checkpoints`: 3 reportes (2º = 3º), `DELETE` inexistente no mata, `LOAD` inexistente sí mata, `LS` final vacío. En `fs_lleno`: `J0` muere por directorio lleno (`4/4`), `J1` encoge `ck_grande` (`23→2` blqs) y muere por falta de FAT (`25 > 23`), `J2` reutiliza los `23` blqs y reporta `00 07 .. 69`. | Solo milisegundos de I/O. Todos los bloques, errores y reportes son 100% deterministas (`GRADO=1`, `1 Core`). |
| **`05_journal`** | Corte A descarta asiento 2 $\Rightarrow$ `modelo` de `256 B` (`V1-BLOQUE-00-111` / `1111...`). Corte B re-aplica asiento 2 $\Rightarrow$ `modelo` de `512 B` (`V2-BLOQUE-00-222` / `2222...`). Doble reinicio idempotente. | Instante exacto dentro de la ventana de `10 s` (Corte A) o `6.5 s` (Corte B) en que se envió `kill -9`. |
| **`06_estabilidad`** | `13/13` Jobs finalizan en `EXIT`, 12 reportes de `320 B` con los bytes exactos de la tabla 6.3, `INFO` final con `0` marcos y `0` offload ocupados, `LS` final con `est_1..est_6` de `160 B` (`18` bloques). | Orden de los 12 reportes, `JID` asignado a cada `EST_k_2` (`7..12` según qué `EST_k_1` llegó primero a `PC 42 INIT_JOB`) y cantidad de reemplazos según el momento de conexión/caída de Cores. |

---

# Referencias

- Repositorio oficial de pruebas de la cátedra: [sisoputnfrba/entrenados-pruebas](https://github.com/sisoputnfrba/entrenados-pruebas)
- Escenarios, scripts `.asm`, binarios `.bin` y configuraciones de entregas finales: [entregas_finales — sisoputnfrba/entrenados-pruebas](https://github.com/sisoputnfrba/entrenados-pruebas/tree/main/entregas_finales)
- Documento oficial de pruebas finales: `2c2026 - EntrenadOS - Pruebas.pdf` (material de la cátedra, no incluido en el repositorio)
- Enunciado oficial del Trabajo Práctico: `TP 2C2026 - EntrenadOS.pdf` (material de la cátedra, no incluido en el repositorio)
- Implementación de retardos, semántica de instrucciones y filesystem relevada en el repositorio:
  - Core y ciclo de instrucción: [instrucciones.c](../core/src/instrucciones.c), [mmu.c](../core/src/mmu.c), [ciclo_instruccion.c](../core/src/ciclo_instruccion.c)
  - Planificador y algoritmos: [planificador_sched.c](../planificador/src/planificador_sched.c), [planificador_syscalls.c](../planificador/src/planificador_syscalls.c)
  - Placa, paginación y offload: [placa_handlers.c](../placa/src/placa_handlers.c), [placa_paginacion.c](../placa/src/placa_paginacion.c), [placa_offload.c](../placa/src/placa_offload.c)
  - Storage, FAT32_TRAIN y Journal WAL: [filesystem.c](../storage/src/filesystem.c), [journal.c](../storage/src/journal.c)
  - Evidencias reales del repositorio para contraste: [evidencias_pruebas_finales_completas/](../evidencias_pruebas_finales_completas/)
