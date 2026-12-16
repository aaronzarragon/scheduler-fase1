# Simulador de Kernel — Planificación de CPU y Memoria Paginada

Proyecto de **Sistemas Operativos** (UCAB, 2026). Simula en C++17 un kernel con dos hilos POSIX:
- Un **planificador de CPU** con Round Robin o SRTF (Fase I).
- Una **MMU con paginación bajo demanda** y reemplazo de páginas FIFO o LRU (Fase II).

Todo se maneja desde una consola interactiva.

**Versión actual:** [`v2.0-fase2`](https://github.com/aaronzarragon/scheduler-fase1/releases/tag/v2.0-fase2)

## Arquitectura en breve

| Parte | Archivos | Qué hace |
|---|---|---|
| Hilo CLI | `src/cli.cpp` | Lee y valida los comandos, y muestra el estado. |
| Hilo motor | `src/scheduler.cpp` | En cada tick elige el proceso (RR o SRTF), le pide a la MMU la página de ese tick, descuenta la ráfaga y avanza el reloj. |
| MMU | `include/mmu.h`, `src/mmu.cpp` | Gestiona la RAM, las tablas de páginas y el reemplazo FIFO/LRU. |
| Estado compartido | `include/shared_state.h`, `include/pcb.h` | Guarda los PCB, la cola de listos, el reloj y el Gantt. Lo protege un único mutex, `g_mutex`. |

**Memoria (Fase II)**
- La RAM tiene **64 KB divididos en 8 marcos de 8 KB**.
- Cada proceso tiene su propia tabla de páginas, vinculada al PCB **solo por el PID**. El PCB no guarda nada de memoria.
- Cada proceso recibe una secuencia aleatoria de referencias, una por cada tick de CPU.
- Cada proceso puede ocupar **como máximo 3 marcos**. El reemplazo es local, con FIFO o LRU.
- Cuando un proceso termina, sus marcos se liberan.

## Compilar y ejecutar

Necesitas Linux, WSL o macOS, con `g++` (C++17) y `make`.

```bash
cd scheduler
make
./scheduler
```

`make clean` borra los objetos y el ejecutable.

## Comandos

| Comando | Descripción |
|---|---|
| `create <nombre> <burst> <tam_kb> [prio]` | Crea un proceso. `tam_kb` va de 1 a 64 y `prio` de 1 a 5 (por defecto 3). |
| `load <archivo>` | Carga procesos desde un archivo con 5 columnas: `NOMBRE, BURST, PRIO, ARRIVAL, TAM_KB`. |
| `ps` / `pcb <PID>` | Lista los procesos o muestra el PCB de uno. |
| `set_sched <RR\|SRTF> [quantum]` | Elige el algoritmo de planificación. |
| `set_speed <ms>` | Fija la duración de un tick, entre 50 y 5000 ms. |
| `start` / `pause` | Inicia, reanuda o pausa el motor. |
| `gantt` / `stats` | Muestra el diagrama de Gantt o las métricas (WT, TAT, RT y uso de CPU). |
| `set_repl <FIFO\|LRU>` | Elige la política de reemplazo de páginas (por defecto FIFO). |
| `mem` | Muestra el mapa de los 8 marcos de la RAM. |
| `pagetable <PID>` | Muestra la tabla de páginas y la secuencia de referencias de un proceso. |
| `pagefaults` | Muestra el historial de hits, faults y reemplazos, con un resumen. |
| `help` / `exit` | Muestra la ayuda o sale del simulador. |

Ante una entrada inválida, el simulador muestra un mensaje de error con su categoría y sigue esperando comandos.

## Escenarios de prueba

**Escenario 1: RR con FIFO**
```
set_sched RR 2
create Proc_A 5 32 1
create Proc_B 3 16 2
pagetable 1
start
```
Para revisar el estado durante la ejecución, usa `pause`, `mem` y `pagetable 1`. Al final, `pagefaults` muestra el historial completo.

**Escenario 2: SRTF con LRU**, usando el lote `prueba_mem.txt`:
```
set_repl LRU
set_sched SRTF
load prueba_mem.txt
start
```
Al terminar, `pagefaults` muestra los reemplazos LRU.

El archivo `workload_test.txt` es el lote de prueba de la Fase I, adaptado a 5 columnas.

## Documentación

- [Informe técnico — Fase I](docs/Informe_Tecnico_Fase1.pdf): planificación de CPU, hilos y Shell.
- [Informe técnico — Fase II](docs/Informe_Tecnico_Fase2.pdf): MMU, tablas de páginas, FIFO/LRU, pruebas y anexo de uso de IA.
- [CONTRIBUTING.md](CONTRIBUTING.md): flujo de trabajo con Gitflow.

## Equipo

| Integrante | Fase II |
|---|---|
| Aaron Zarraga | MMU (RAM, tablas de páginas, FIFO/LRU) e integración en el motor |
| Sebastianno Verrocchi | CLI extendida (`create`/`load` con tamaño, `set_repl`, `mem`, `pagetable`, `pagefaults`) |
| Carlos La Verde | Infraestructura (compilación, semilla aleatoria y lotes de prueba) |

Cátedra de Sistemas Operativos, profesor Marcel J. Castro G.
