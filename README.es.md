# EntrenadOS — Simulador de SO distribuido en C

[![CI](https://github.com/MaximoHidalgo/distributed-os-simulator/actions/workflows/ci.yml/badge.svg)](https://github.com/MaximoHidalgo/distributed-os-simulator/actions/workflows/ci.yml)

[🇬🇧 English](./README.md) · 🇦🇷 Español

Simulador de sistema operativo distribuido escrito en C. Cinco procesos cooperan por sockets TCP con un protocolo binario propio y reproducen los subsistemas centrales de un SO: planificador de procesos, CPUs multicore, memoria virtual paginada con área de swap y un filesystem tipo FAT con *journaling* (write-ahead log) y recuperación ante caídas.

Trabajo práctico grupal (5 integrantes) de Sistemas Operativos en la UTN FRBA, aprobado. Este repositorio contiene la versión final.

![Ejecución multipanel de EntrenadOS en Windows Terminal](./_documentacion/assets/entrenados-live-demo.png)

## Características

- **Planificador (kernel)**: modelo de 5 estados, planificador de largo plazo con grado de multiprogramación y políticas de corto plazo **FIFO**, **Round Robin** (hilo de quantum dedicado) y **HRRN** (response ratio con alisado exponencial de las estimaciones de ráfaga).
- **CPU multicore**: ciclo fetch/decode/execute/check-interrupt, registros, set de instrucciones propio, MMU con detección de page faults, syscalls y desalojo cooperativo. Los Cores pueden conectarse y desconectarse en caliente (probado con `kill -9` sobre un Core activo).
- **Memoria virtual**: paginación bajo demanda, tablas de páginas por Job, reemplazo **LRU** y **CLOCK-M**, bloqueo de páginas durante I/O y archivo de offload (swap) persistente.
- **Filesystem**: estilo FAT32 (superbloque, tabla de asignación encadenada, directorio) con **journal write-ahead** (`START`/`MOD`/`COMMIT`/`APPLIED`) y *replay* automático tras una caída.
- **Concurrencia**: pthreads, mutexes y semáforos; auditado con **Valgrind** (leaks y accesos inválidos).
- **Calidad**: **138 tests unitarios** en 27 suites con [CSpec](https://github.com/mumuki/cspec), ejecutados por CI en cada push.

## Arquitectura

```mermaid
flowchart LR
    subgraph Ejecucion
        C1[Core 1]
        C2[Core 2]
        CN[Core N]
    end
    P["Planificador<br/>(kernel)<br/>:8080"]
    M["Placa<br/>(memoria + offload)<br/>:8081"]
    S["Storage<br/>(filesystem + journal)<br/>:8082"]

    C1 & C2 & CN -->|dispatch / syscalls| P
    C1 & C2 & CN -->|lecturas y escrituras de páginas| M
    P -->|reserva de memoria de Jobs| M
    P -->|archivos y checkpoints| S
```

| Módulo | Rol | Docs |
| --- | --- | --- |
| `utils` | Librería estática compartida: sockets, serialización binaria, handshake | [UTILS](./_documentacion/modulos/UTILS.md) |
| `core` | CPU virtual, MMU, set de instrucciones, syscalls | [CORE](./_documentacion/modulos/CORE.md) |
| `placa` | Gestor de memoria: paginación, reemplazo, offload | [PLACA](./_documentacion/modulos/PLACA.md) |
| `planificador` | Kernel: ciclo de vida de procesos y planificadores | [PLANIFICADOR](./_documentacion/modulos/PLANIFICADOR.md) |
| `storage` | Filesystem y journaling | [STORAGE](./_documentacion/modulos/STORAGE.md) |

Las decisiones de diseño, sus trade-offs y los bugs hallados en las auditorías están en [`_documentacion/`](./_documentacion/README.md).

## Cómo empezar

### Opción A: Docker (Windows, macOS y Linux)

```powershell
.\run_docker.ps1 rebuild-image   # construye la imagen de desarrollo (una vez)
.\run_docker.ps1 build           # compila todos los módulos
.\run_docker.ps1 test            # corre los 138 tests unitarios
.\run_docker.ps1 plani_fifo      # corre un escenario end-to-end (también: plani_rr, plani_hrrn,
                                 # memoria_lru, memoria_clockm, servicios, storage_*, journal_*, estabilidad)
```

`.\run_docker.ps1 help` lista todas las acciones y opciones (`-Headless`, `-Layout windows`, `-DelaySeconds`...).

### Opción B: Linux nativo

Requisitos: `build-essential`, `libreadline-dev`, [so-commons-library](https://github.com/sisoputnfrba/so-commons-library) y [CSpec](https://github.com/mumuki/cspec).

```bash
make all             # compila todos los módulos (cada uno también por separado: make -C core)
make test-unitarios  # tests unitarios de todos los módulos
make run_01_plani_fifo   # escenario end-to-end (requiere xterm; ver el Makefile para la lista completa)
```

## Escenarios y evidencias

Los seis escenarios oficiales (planificación, memoria, servicios, storage, recuperación del journal y una corrida de estabilidad con 13 Jobs y Cores dinámicos) están en [`pruebasARealizar/`](./pruebasARealizar/entrenados-pruebas-main/README.md), provistos por la cátedra. Los logs de las corridas finales se conservan en [`evidencias_pruebas_finales_completas/`](./evidencias_pruebas_finales_completas).

## Estructura del repositorio

```text
core/  placa/  planificador/  storage/  utils/   # un Makefile por módulo, tests en <módulo>/tests
_documentacion/                                  # documentación técnica, auditorías, guía de tests
pruebasARealizar/                                # configs y scripts de los escenarios
evidencias_pruebas_finales_completas/            # logs de las corridas finales
Dockerfile.dev  run_docker.ps1                   # entorno reproducible
.github/workflows/ci.yml                         # build + tests en cada push
```

## Equipo

Máximo Hidalgo, DeivProgramming, Luca Tanner, Elian Spal y Máximo Pisciottano.

# Referencias

- [so-commons-library](https://github.com/sisoputnfrba/so-commons-library): librería de utilidades de la cátedra (config, logging, colecciones, bitarray).
- [CSpec](https://github.com/mumuki/cspec) y su [guía de la cátedra](https://docs.utnso.com.ar/guias/herramientas/cspec): framework de tests unitarios.
- [entrenados-pruebas](https://github.com/sisoputnfrba/entrenados-pruebas): escenarios end-to-end oficiales.
- [Manual de Valgrind](https://valgrind.org/docs/manual/manual.html): auditoría de leaks y errores de memoria.
- Archivos del repositorio consultados: [`Makefile`](./Makefile), [`Dockerfile.dev`](./Dockerfile.dev), [`run_docker.ps1`](./run_docker.ps1), [`_documentacion/DOCUMENTACION_TESTS.md`](./_documentacion/DOCUMENTACION_TESTS.md), [`_documentacion/modulos/`](./_documentacion/modulos).
