# Guía de Configuración de Entornos: Local vs Máquina Virtual (VM)

Este documento detalla los parámetros de configuración de cada módulo del proyecto, explicando la diferencia entre los valores utilizados para el **desarrollo y pruebas locales** (máquinas personales) y los valores esperados en la **Máquina Virtual de la Cátedra** (usuario `utnso`).

---

## 📌 Contexto y Problemática

En la Máquina Virtual oficial de la materia, el usuario predeterminado es `utnso`, por lo que las rutas absolutas estándar del enunciado apuntan a `/home/utnso/...`.

En un entorno local de desarrollo (por ejemplo en tu computadora personal):
- El usuario suele ser distinto (ej. `maximo`), por lo que `/home/utnso` no existe y el sistema operativo deniega la creación directa de carpetas en `/home/` por permisos de usuario no-root.
- Si los archivos de configuración contienen rutas como `/home/utnso/...`, los módulos fallarán al intentar abrir o crear archivos (`ENOENT` o `Permission denied`).

Por este motivo, para el desarrollo local se utilizan **rutas relativas** a cada módulo (`./data/`, `./datos/`, etc.), las cuales funcionan en cualquier máquina sin depender del usuario del sistema.

---

## 📋 Tabla Comparativa de Configuraciones

| Módulo | Archivo de Configuración | Parámetro | Valor Local (Desarrollo) | Valor VM Cátedra (Pruebas / Entrega) | Descripción |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Storage** | `storage/configs/storage.config` | `PATH_STORAGE` | `./data/` | `/home/utnso/storage/` | Carpeta donde se almacenan `storage.dat` (volumen FAT32) y `journal.log`. |
| **Planificador** | `planificador/configs/planificador.config` | `PATH_DATOS` | `./datos/` | `/home/utnso/datos/` | Directorio donde residen los archivos de datos que lee la syscall `LOAD_BATCH`. |
| **Planificador** | `planificador/configs/planificador.config` | `PATH_REPORTES` | `./reportes.log` | `/home/utnso/reportes.log` | Archivo de texto donde la syscall `REPORT` persiste las lecturas solicitadas. |
| **Placa** | `placa/configs/placa.config` | `PATH_OFFLOAD` | `./data/offload.dat` | `/home/utnso/offload.dat` | Archivo binario de memoria secundaria para la paginación / offload. |
| **Placa** | `placa/configs/placa.config` | `PATH_INSTRUCCIONES` | `./instrucciones/` | `/home/utnso/scripts/` | Carpeta donde residen los pseudocódigos/instrucciones de los Jobs. |

---

## 🛠️ Detalle por Módulo

### 1. Storage (`storage/configs/storage.config`)
- **En Local:**
  ```ini
  PATH_STORAGE=./data/
  ```
  El módulo creará automáticamente la carpeta `storage/data/` y los archivos `storage.dat` y `journal.log`.
- **En la VM:**
  ```ini
  PATH_STORAGE=/home/utnso/storage/
  ```
  El código cuenta con creación automática del directorio (`mkdir -p`), por lo que asegurará la carpeta `/home/utnso/storage/` en caso de que aún no exista en la VM.

---

### 2. Planificador (`planificador/configs/planificador.config`)
- **En Local:**
  ```ini
  PATH_DATOS=./datos/
  PATH_REPORTES=./reportes.log
  ```
- **En la VM:**
  ```ini
  PATH_DATOS=/home/utnso/datos/
  PATH_REPORTES=/home/utnso/reportes.log
  ```
  Asegurarse de colocar en `/home/utnso/datos/` los archivos de prueba que requieran las syscalls de los scripts de la cátedra.

---

### 3. Placa (`placa/configs/placa.config`)
- **En Local:**
  ```ini
  PATH_INSTRUCCIONES=./instrucciones/
  PATH_OFFLOAD=./data/offload.dat
  ```
- **En la VM:**
  ```ini
  PATH_INSTRUCCIONES=/home/utnso/scripts/
  PATH_OFFLOAD=/home/utnso/offload.dat
  ```

---

## 🚀 Despliegue en VM con `so-deploy`

Cuando se vaya a evaluar o realizar una prueba formal en la máquina virtual de la cátedra con [so-deploy]:
1. Verificar si los tests provistos por la cátedra proporcionan sus propios archivos `.config` o si leen los del repositorio.
2. Si se usan los `.config` del repositorio dentro de la VM, recordar ajustar los valores de la columna **Valor VM Cátedra** listados en la tabla anterior.
3. Si los módulos se corren en diferentes máquinas virtuales por red, ajustar también los parámetros `IP_*` en cada `.config` con las IPs correspondientes de la red de la VM.
