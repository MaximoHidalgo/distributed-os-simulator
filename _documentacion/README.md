# Carpeta de Documentación del Proyecto (EntrenadOS)

Bienvenido al repositorio central de documentación de **EntrenadOS** (`tp-2026-2c-el-anteultimo-paradigma`). Aquí se centraliza todo el material técnico, conceptual, arquitectónico y operativo del proyecto.

---

## 1. Documentación General del Sistema

* **[`DOCUMENTACION_TECNICA.md`](./DOCUMENTACION_TECNICA.md)**: Manual técnico y conceptual general del sistema (diseño de Placa, Sockets, Planificador, Storage, compilación, Makefiles y suite de tests).
* **[`GUIA_ESTUDIO_ORAL_COLOQUIO.md`](./GUIA_ESTUDIO_ORAL_COLOQUIO.md)**: Guía de estudio para el coloquio oral relacionando las 14 unidades teóricas de Sistemas Operativos con la implementación real del TP, trade-offs, flujos end-to-end y banco de preguntas frecuentes.
* **[`GUIA_EJECUCION_PRUEBAS_FINALES.md`](./GUIA_EJECUCION_PRUEBAS_FINALES.md)**: Instructivo paso a paso para ejecutar las 6 pruebas finales en 4 PCs separadas (IPs, `make limpiar-prueba`, orden de arranque, dinámica en vivo y validaciones), además de ejecución local con `Makefile` y auditoría con Valgrind.
* **[`RESOLUCION_TEORICA_PRUEBAS_FINALES.md`](./RESOLUCION_TEORICA_PRUEBAS_FINALES.md)**: Resolución analítica completa de las 6 pruebas oficiales (`sisoputnfrba/entrenados-pruebas`) con modelo de tiempos, órdenes de ejecución, diagramas de Gantt, evolución de memoria/FAT/Journal y salidas exactas de `reportes.log` para contrastar contra las evidencias reales.
* **[`AUDITORIA_FINAL_Y_CORRECCIONES.md`](./AUDITORIA_FINAL_Y_CORRECCIONES.md)**: Informe integral de auditoría contra la consigna y las pruebas finales, bugs P0/P1/P2 corregidos, normalización de logs obligatorios y resultados de Valgrind y los 6 escenarios de entrega final.
* **[`AUDITORIA_VALGRIND_Y_CONCURRENCIA.md`](./AUDITORIA_VALGRIND_Y_CONCURRENCIA.md)**: Documentación dedicada a la erradicación de Memory Leaks con Valgrind y análisis de condiciones de carrera, exclusión mutua (mutexes) y semáforos.
* **[`DOCUMENTACION_TESTS.md`](./DOCUMENTACION_TESTS.md)**: Guía completa de la suite de pruebas unitarias (**CSpec**), reglas de generación 1:1, compatibilidad con IntelliSense, patrones de mocking y detalle de los 138 tests.
* **[`CORRECCIONES_Y_AJUSTES_TESTS.md`](./CORRECCIONES_Y_AJUSTES_TESTS.md)**: Detalle técnico de las correcciones de simetría en el protocolo binario, visibilidad de prototipos y fixtures sin leaks motivados por la expansión de la suite.
* **[`CONFIGURACIONES.md`](./CONFIGURACIONES.md)**: Guía de configuración para entornos de desarrollo locales vs la Máquina Virtual oficial.
* **[`TP 2C2026 - EntrenadOS.pdf`](./TP%202C2026%20-%20EntrenadOS.pdf)**: Enunciado oficial de la cátedra de Sistemas Operativos (UTN FRBA).

---

## 2. Documentación Detallada por Módulo (`modulos/`)

Cada uno de estos documentos detalla **qué hace cada archivo del módulo y cómo lo hace**, integrando los conceptos teóricos de Sistemas Operativos con el código fuente y las exigencias de la consigna oficial:

* **[`modulos/UTILS.md`](./modulos/UTILS.md)**:
  - Librería estática compartida (`libutils.a`).
  - Sockets de Berkeley sobre TCP (`SOCK_STREAM`), framing de longitud prefijada.
  - Motor de serialización binaria (`t_buffer`, `t_buffer_reader`).
  - Handshake y contexto de ejecución (`t_contexto_ejecucion`).
* **[`modulos/CORE.md`](./modulos/CORE.md)**:
  - CPU Virtual y modelo de ejecución Von Neumann (Fetch, Decode, Execute, Check Interrupt).
  - Registros de hardware (AX-DX, PC, P0-P5, E1-E3).
  - Conjunto de instrucciones (aritméticas, bifurcación JNZ y Machine Learning).
  - Unidad de Manejo de Memoria (MMU), paginación y detección de Page Faults.
  - Llamadas al sistema (Syscalls) y desalojo cooperativo hacia el Planificador.
* **[`modulos/PLACA.md`](./modulos/PLACA.md)**:
  - Administrador de Memoria Central y memoria virtual paginada.
  - Paginación bajo demanda, tablas de páginas por Job y marcos de RAM simulada.
  - Archivo de intercambio persistente a disco (Offload / SWAP).
  - Algoritmos de reemplazo de páginas (**CLOCK-M** y **LRU**).
  - Lockeo de páginas durante operaciones I/O y consola local de métricas.
* **[`modulos/PLANIFICADOR.md`](./modulos/PLANIFICADOR.md)**:
  - Kernel del Sistema Operativo y modelo de 5 estados del proceso (PCB).
  - Planificación de largo plazo y control del grado de multiprogramación con semáforos.
  - Algoritmos de corto plazo: **FIFO**, **Round Robin** (con hilo de quantum) y **HRRN** (fórmula $1 + \frac{W}{S}$ con alisado exponencial $\alpha$).
  - Dispatch a múltiples Cores concurrentes y atención de Syscalls.
* **[`modulos/STORAGE.md`](./modulos/STORAGE.md)**:
  - Subsistema de persistencia en disco y sistema de archivos **FAT32** (`FAT32_TRAIN`).
  - Superbloque, tabla de asignación encadenada (FAT) y directorio de Checkpoints.
  - Motor de **Journaling (Write-Ahead Logging / WAL)** con transacciones atómicas (`START`, `MOD`, `COMMIT`, `APPLIED`).
  - Recuperación automática ante caídas (*Crash Recovery / Replay*).

---

## 3. Comandos de Prueba Rápida

```bash
# Ejecutar toda la suite de tests unitarios:
make test-unitarios

# O por módulo individual:
make -C utils test
make -C core test
make -C placa test
make -C planificador test
make -C storage test
```
