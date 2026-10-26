# Documentación del Módulo: `storage`

El módulo `storage` administra el subsistema de persistencia en disco del sistema **EntrenadOS**. Implementa un sistema de archivos emulado basado en una arquitectura **FAT32 (File Allocation Table)** para almacenar y recuperar los puntos de control (**Checkpoints**) del entrenamiento de redes neuronales, garantizando la consistencia y atomicidad de las operaciones ante fallas mediante un mecanismo de registro transaccional previo (**Journaling / Write-Ahead Logging**).

---

## 1. Fundamentos Teóricos de Sistemas Operativos

### 1.1 Arquitectura del Sistema de Archivos FAT
La asignación de bloques mediante **File Allocation Table (FAT)** es una técnica de asignación encadenada no contigua indexada en una tabla en memoria:
- El disco se divide en **bloques o clústeres** de tamaño uniforme.
- La tabla FAT contiene una entrada por cada bloque del disco. El valor contenido en la entrada indica el número del **siguiente bloque** que compone el archivo.
- Los archivos se representan mediante una entrada de directorio que almacena únicamente el **bloque inicial**. Para leer o escribir el archivo, el sistema operativo sigue los enlaces de la FAT hasta encontrar la marca de fin de archivo (`EOF` / `0x0FFFFFFF`).

```
Directorio: ["pesos.bin" -> Bloque Inicial: 3]
FAT:
  Entrada 3: 5
  Entrada 5: 8
  Entrada 8: 0x0FFFFFFF (Fin de Archivo)
Cadena resultante: Bloque 3 ──> Bloque 5 ──> Bloque 8
```

Ventajas teóricas:
1. **Elimina la fragmentación externa**: Cualquier bloque libre puede ser aprovechado sin requerir espacio contiguo.
2. **Crecimiento dinámico**: Los archivos pueden crecer simplemente encadenando nuevas entradas libres en la FAT.
3. **Lectura secuencial rápida**: La tabla FAT completa se almacena en memoria RAM, por lo que buscar el siguiente bloque no requiere mover los cabezales mecánicos del disco físico.

### 1.2 Journaling y Consistencia Transaccional (Write-Ahead Logging - WAL)
En sistemas de archivos convencionales, si ocurre un corte de energía (*crash*) mientras se actualizan los punteros de la FAT y los metadatos del directorio, el sistema de archivos puede quedar en un estado inconsistente (bloques huérfanos, cadenas cruzadas o pérdida de datos).

Para prevenirlo, `storage` implementa **Transacciones Atómicas con Journaling**:
```
┌─────────────────────────────────┐
│ 1. INICIAR TRANSACCIÓN (START)  │
└────────────────┬────────────────┘
                 ▼
┌─────────────────────────────────┐
│ 2. REGISTRAR MODIFICACIONES     │ (Escribe qué cambiará en FAT/DIR/Datos)
└────────────────┬────────────────┘
                 ▼
┌─────────────────────────────────┐
│ 3. COMMIT TRANSACCIÓN           │ (Fuerza vaciado a disco físico con fsync)
└────────────────┬────────────────┘
                 ▼
┌─────────────────────────────────┐
│ 4. APLICAR EN FILESYSTEM        │ (Actualiza el archivo binario real)
└────────────────┬────────────────┘
                 ▼
┌─────────────────────────────────┐
│ 5. APPLIED TRANSACCIÓN          │ (Marca transacción consumada)
└─────────────────────────────────┘
```

**Recuperación tras Caídas (Crash Recovery)**:
Al iniciar Storage, el módulo examina el archivo de Journal. Si detecta transacciones que poseen la marca de `COMMIT` pero **carecen de la marca de `APPLIED`**, deduce que el proceso colapsó durante la escritura real. En consecuencia, ejecuta una **reproducción (*Replay*)** de las operaciones comprometidas, restaurando la coherencia del sistema de archivos al 100%.

---

## 2. Estructuras de Datos y Modelo Conceptual

### 2.1 Superbloque (`t_superbloque`)
Ubicación: [`storage/src/filesystem.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/filesystem.h#L11-L16)

Reside en el **Bloque 0** del archivo de disco. Define la geometría y formato del medio:
```c
typedef struct __attribute__((packed)) {
    char firma[11];               // Firma identificadora: "FAT32_TRAIN" (11 bytes)
    uint32_t tam_bloque;          // Tamaño en bytes de cada bloque (ej. 64B)
    uint32_t cant_bloques;        // Cantidad total de bloques en el medio (ej. 32)
    uint32_t bloques_directorio;  // Cantidad de bloques reservados para el directorio
} t_superbloque;
```

### 2.2 Entrada de Directorio (`t_entrada_directorio`)
Ubicación: [`storage/src/filesystem.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/filesystem.h#L18-L23)

Cada archivo de Checkpoint ocupa una entrada fija de 32 bytes en la tabla de directorio:
```c
typedef struct __attribute__((packed)) {
    uint8_t estado;               // 0 = Entrada Libre / Borrada, 1 = Entrada Ocupada
    char nombre[23];              // Nombre del archivo (máximo 22 chars + \0)
    uint32_t tamanio;             // Tamaño exacto del payload en bytes
    uint32_t bloque_inicial;      // Índice del primer bloque de datos en la FAT
} t_entrada_directorio;
```

### 2.3 Constantes Especiales de la FAT
* `FAT_LIBRE (0x00000000)`: El bloque está disponible para ser asignado.
* `FAT_FIN (0x0FFFFFFF)`: Marca de fin de encadenamiento (`EOF`).
* `FAT_RESERVADO (0x0FFFFFFE)`: Bloque ocupado por metadatos (Superbloque, FAT o Directorio).

---

## 3. Análisis Archivo por Archivo

### 3.1 [`main.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/main.c)
* **Qué hace**: Punto de entrada del binario de Storage.
* **Cómo lo hace**:
  1. Valida el paso del archivo de configuración: `./bin/storage <path_config>`.
  2. Llama a `inicializar_entorno_storage()` para formatear o montar el sistema de archivos y el journal.
  3. Lanza el servidor multihilo con `iniciar_servidor_storage()`.

---

### 3.2 [`storage_utils.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/storage_utils.h) y [`storage_utils.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/storage_utils.c)
* **Qué hace**: Carga configuraciones, vincula el Filesystem con el Journal y atiende conexiones del Planificador.
* **Cómo lo hace**:
  1. `inicializar_entorno_storage`:
     - Carga claves: `PUERTO_ESCUCHA`, `PUNTO_MONTAJE`, `CANT_BLOQUES`, `TAM_BLOQUE`, `BLOQUES_DIRECTORIO`, `RETARDO_ACCESO_BLOQUE`, `RETARDO_COMMIT`.
     - Inicializa el subsistema de Journal en `punto_montaje/journal.log` con `journal_inicializar()`.
     - Inicializa el subsistema de Filesystem en `punto_montaje/filesystem.bin` con `filesystem_inicializar()`.
     - Vincula ambos componentes mediante `filesystem_asignar_journal(fs, journal)`.
     - Ejecuta la recuperación por Journal: `journal_recuperar(journal, ..., fs)`.
  2. `iniciar_servidor_storage`:
     - Abre el socket servidor en `PUERTO_ESCUCHA`.
     - Acepta la conexión del Planificador, realiza el handshake y procesa en bucle las peticiones de checkpoint:
       - `GUARDAR_CHECKPOINT`: Desempaqueta nombre de archivo y payload, invocando a `filesystem_guardar_checkpoint()`.
       - `CARGAR_CHECKPOINT`: Busca el checkpoint con `filesystem_cargar_checkpoint()` y devuelve el payload binario empaquetado.
       - `ELIMINAR_CHECKPOINT`: Desasigna el archivo mediante `filesystem_eliminar_checkpoint()`.

---

### 3.3 [`filesystem.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/filesystem.h) y [`filesystem.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/filesystem.c)
* **Qué hace**: Implementa la estructura del disco, lectura/escritura de bloques, asignación en la FAT y directorio.
* **Cómo lo hace**:
  1. `filesystem_inicializar`:
     - Calcula la cantidad de bloques que ocupa la FAT: $\lceil \frac{\text{cant\_bloques} \times 4}{\text{tam\_bloque}} \rceil$.
     - Determina el mapa de bloques:
       - Bloque 0: Superbloque.
       - Bloques 1 a $K$: Tabla FAT.
       - Bloques $K+1$ a $M$: Directorio.
       - Bloques $M+1$ en adelante: Bloques de Datos.
     - Abre o crea el archivo binario `filesystem.bin` truncándolo al tamaño exacto: $\text{cant\_bloques} \times \text{tam\_bloque}$.
     - Si es un medio nuevo, escribe el Superbloque con la firma `"FAT32_TRAIN"`, formatea las entradas de la FAT y pone todas las entradas del directorio en `ESTADO_LIBRE`.
     - Carga la tabla FAT y el directorio en memoria RAM para acelerar los accesos.
  2. `filesystem_guardar_checkpoint(fs, nombre, datos, tamanio)`:
     - Inicia una transacción en el Journal: `journal_iniciar_asiento(fs->journal, &id)`.
     - Busca una entrada libre en el directorio.
     - Calcula la cantidad de bloques requeridos: $\lceil \frac{\text{tamanio}}{\text{tam\_bloque}} \rceil$.
     - Busca bloques libres en la FAT (`fat[i] == FAT_LIBRE`), encadenándolos y marcando el último con `FAT_FIN`.
     - Registra cada modificación en el Journal (`MOD OP_FAT`, `MOD OP_DIR`, `MOD OP_WRITE`).
     - Realiza `journal_commit(fs->journal, id)`.
     - Escribe los datos en los bloques físicos correspondientes aplicando el retardo configurado (`usleep(retardo_acceso_bloque * 1000)`).
     - Actualiza la entrada de directorio con `nombre`, `tamanio` y `bloque_inicial`.
     - Marca la transacción como consumada: `journal_applied(fs->journal, id)`.
  3. `filesystem_cargar_checkpoint(fs, nombre, datos, tamanio)`:
     - Busca la entrada en el directorio cuyo `nombre` coincida y `estado == ESTADO_OCUPADO`.
     - Reserva un buffer de tamaño `tamanio`.
     - Recorre la cadena de la FAT: lee el bloque actual con `pread()`, copia los datos al buffer respetando el retardo de disco, y avanza al bloque apuntado por la entrada en la FAT hasta alcanzar `FAT_FIN`.
  4. `filesystem_eliminar_checkpoint(fs, nombre)`:
     - Localiza el archivo en el directorio.
     - Recorre su cadena de la FAT liberando cada bloque (`fat[i] = FAT_LIBRE`).
     - Marca la entrada del directorio como `estado = ESTADO_LIBRE`.
     - Registra y compromete las operaciones en el Journal.

---

### 3.4 [`journal.h`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/journal.h) y [`journal.c`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/src/journal.c)
* **Qué hace**: Motor de registro previo a la escritura (WAL) y reproducción tras caídas.
* **Cómo lo hace**:
  1. `journal_inicializar`: Abre el archivo de texto en `path` en modo appending `"a+"`, inicializa el mutex `journal->mutex` y obtiene su file descriptor.
  2. `journal_iniciar_asiento`: Genera un identificador atómico incremental protegido por `journal->mutex` (`proximo_id++`) y escribe la línea `RECORD_STARTED|<id>\n`.
  3. `journal_agregar_modificacion`: Escribe líneas con formato `<TIPO>|<id>|<DATOS>\n`.
  4. `journal_commit`: Escribe `RECORD_COMMITED|<id>\n`, aplica el retardo de commit configurado y asegura la persistencia en el medio físico mediante `fsync(journal->fd)`.
  5. `journal_applied`: Escribe `RECORD_APPLIED|<id>\n` y fuerza `fsync()`.
  6. `journal_recuperar`:
     - Lee secuencialmente todas las líneas del log de journal.
     - Mantiene una tabla de estados por ID de transacción (`iniciado`, `commit`, `applied`).
     - Identifica transacciones incompletas comprometidas (`commit == true` y `applied == false`).
     - Para cada una, invoca al callback de reproducción (`journal_aplicar_callback`), reescribiendo los bloques o entradas de directorio afectados, y finalmente emite el log obligatorio de replay.

---

## 4. Requisitos y Logs Obligatorios de la Consigna

En el documento de consigna (`TP 2C2026 - EntrenadOS.pdf`, pág. 32):
* **Acceso a Bloque**:
  `"## Acceso a Bloque - Bloque: <NUM_BLOQUE> - Operación: <LEER/ESCRIBIR>"`
* **Acceso a FAT**:
  `"## Acceso a FAT - Entrada: <ENTRADA> - Valor: <VALOR>"`
* **Checkpoint Creado**:
  `"## Checkpoint Creado: <NOMBRE> - Bloques: <CANT_BLOQUES>"`
* **Checkpoint Leído**:
  `"## Checkpoint Leído: <NOMBRE>"`
* **Checkpoint Eliminado**:
  `"## Checkpoint Eliminado: <NOMBRE>"`
* **Commit de Journal**:
  `"## Transacción Commit: ID <ID>"`
* **Recuperación tras Caída**:
  `"## Recuperación Journal: Replay Transacción <ID>"`

---

## 5. Configuración y Tests Unitarios

* **Archivo de Configuración (`storage.config`)**:
  - `PUERTO_ESCUCHA`: Puerto de escucha para recibir pedidos del Planificador.
  - `PUNTO_MONTAJE`: Directorio donde residen `filesystem.bin` y `journal.log`.
  - `CANT_BLOQUES`: Cantidad de bloques del medio de almacenamiento.
  - `TAM_BLOQUE`: Tamaño de cada bloque en bytes.
  - `BLOQUES_DIRECTORIO`: Cantidad de bloques asignados a la tabla de directorio.
  - `RETARDO_ACCESO_BLOQUE`: Retardo en ms por cada lectura/escritura de bloque.
  - `RETARDO_COMMIT`: Retardo en ms al persistir el commit en el journal.
* **Tests Unitarios en [`storage/tests/`](file:///home/maximo/Documentos/Sistemas_Operativos/tp-2026-2c-el-anteultimo-paradigma/storage/tests)**:
  - 3 archivos de prueba correspondientes a los 3 `.c` del módulo.
  - 9 casos de prueba unitaria ejecutables con `make -C storage test` (9/9 éxitos).
