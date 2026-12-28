# EntrenadOS — Distributed OS Simulator in C

[![CI](https://github.com/MaximoHidalgo/distributed-os-simulator/actions/workflows/ci.yml/badge.svg)](https://github.com/MaximoHidalgo/distributed-os-simulator/actions/workflows/ci.yml)

🇬🇧 English · [🇦🇷 Español](./README.es.md)

A distributed operating system simulator written in C. Five cooperating processes talk over TCP sockets with a custom binary protocol and reproduce the core subsystems of an OS: a process scheduler, multi-core CPUs, demand-paged virtual memory with a swap area, and a FAT-based filesystem with write-ahead journaling and crash recovery.

Built as a team project (5 developers) for the Operating Systems course at UTN FRBA, graded and approved. This repository contains the final version.

![EntrenadOS multi-pane execution in Windows Terminal](./_documentacion/assets/entrenados-live-demo.png)

## Highlights

- **Scheduler (kernel)**: 5-state process model, long-term scheduler with a multiprogramming limit, and short-term policies **FIFO**, **Round Robin** (dedicated quantum thread) and **HRRN** (response ratio with exponential smoothing of burst estimates).
- **Multi-core CPU**: fetch/decode/execute/check-interrupt cycle, register file, custom instruction set, MMU with page-fault detection, syscalls and cooperative preemption. Cores can join and leave at runtime (tested with a `kill -9` on a live core).
- **Virtual memory**: on-demand paging, per-job page tables, page replacement with **LRU** and **CLOCK-M**, page locking during I/O, and a persistent offload (swap) file.
- **Filesystem**: FAT32-style filesystem (superblock, chained allocation table, directory) with a **write-ahead journal** (`START`/`MOD`/`COMMIT`/`APPLIED`) and automatic replay after crashes.
- **Concurrency**: pthreads, mutexes and semaphores; audited with **Valgrind** for leaks and invalid accesses.
- **Quality**: **138 unit tests** in 27 suites with [CSpec](https://github.com/mumuki/cspec), run by CI on every push.

## Architecture

```mermaid
flowchart LR
    subgraph Execution
        C1[Core 1]
        C2[Core 2]
        CN[Core N]
    end
    P["Planificador<br/>(scheduler / kernel)<br/>:8080"]
    M["Placa<br/>(memory + offload)<br/>:8081"]
    S["Storage<br/>(FAT filesystem + journal)<br/>:8082"]

    C1 & C2 & CN -->|dispatch / syscalls| P
    C1 & C2 & CN -->|page reads and writes| M
    P -->|job memory allocation| M
    P -->|files and checkpoints| S
```

| Module | Role | Docs |
| --- | --- | --- |
| `utils` | Shared static library: sockets, binary serialization, handshake | [UTILS](./_documentacion/modulos/UTILS.md) |
| `core` | Virtual CPU, MMU, instruction set, syscalls | [CORE](./_documentacion/modulos/CORE.md) |
| `placa` | Memory manager: paging, replacement, offload | [PLACA](./_documentacion/modulos/PLACA.md) |
| `planificador` | Kernel: process lifecycle and schedulers | [PLANIFICADOR](./_documentacion/modulos/PLANIFICADOR.md) |
| `storage` | Filesystem and journaling | [STORAGE](./_documentacion/modulos/STORAGE.md) |

Design decisions, trade-offs and the bugs found during auditing are documented in [`_documentacion/`](./_documentacion/README.md) (written in Spanish).

## Getting started

### Option A: Docker (works on Windows, macOS and Linux)

```powershell
.\run_docker.ps1 rebuild-image   # build the dev image once
.\run_docker.ps1 build           # compile every module
.\run_docker.ps1 test            # run the 138 unit tests
.\run_docker.ps1 plani_fifo      # run an end-to-end scenario (also: plani_rr, plani_hrrn,
                                 # memoria_lru, memoria_clockm, servicios, storage_*, journal_*, estabilidad)
```

`.\run_docker.ps1 help` lists every action and option (`-Headless`, `-Layout windows`, `-DelaySeconds`...).

### Option B: Native Linux

Requirements: `build-essential`, `libreadline-dev`, [so-commons-library](https://github.com/sisoputnfrba/so-commons-library) and [CSpec](https://github.com/mumuki/cspec).

```bash
make all             # build every module (each one also builds on its own: make -C core)
make test-unitarios  # unit tests for all modules
make run_01_plani_fifo   # end-to-end scenario (needs xterm, see the Makefile for the full list)
```

## End-to-end scenarios and evidence

The six official scenarios (scheduling, memory, services, storage, journal crash recovery and a 13-job stability run with dynamic cores) live in [`pruebasARealizar/`](./pruebasARealizar/entrenados-pruebas-main/README.md), provided by the course. The logs from the final runs are kept in [`evidencias_pruebas_finales_completas/`](./evidencias_pruebas_finales_completas).

## Repository layout

```text
core/  placa/  planificador/  storage/  utils/   # one Makefile per module, tests in <module>/tests
_documentacion/                                  # technical docs, audits, test guide
pruebasARealizar/                                # scenario configs and scripts
evidencias_pruebas_finales_completas/            # logs of the final runs
Dockerfile.dev  run_docker.ps1                   # reproducible environment
.github/workflows/ci.yml                         # build + tests on every push
```

## Team

Máximo Hidalgo, DeivProgramming, Luca Tanner, Elian Spal and Máximo Pisciottano.

# References

- [so-commons-library](https://github.com/sisoputnfrba/so-commons-library): course utility library (config, logging, collections, bitarray).
- [CSpec](https://github.com/mumuki/cspec) and its [course guide](https://docs.utnso.com.ar/guias/herramientas/cspec): unit-testing framework.
- [entrenados-pruebas](https://github.com/sisoputnfrba/entrenados-pruebas): official end-to-end scenarios.
- [Valgrind manual](https://valgrind.org/docs/manual/manual.html): leak and memory-error auditing.
- Repository files consulted: [`Makefile`](./Makefile), [`Dockerfile.dev`](./Dockerfile.dev), [`run_docker.ps1`](./run_docker.ps1), [`_documentacion/DOCUMENTACION_TESTS.md`](./_documentacion/DOCUMENTACION_TESTS.md), [`_documentacion/modulos/`](./_documentacion/modulos).
