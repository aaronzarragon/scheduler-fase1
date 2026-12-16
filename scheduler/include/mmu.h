#pragma once
#include <vector>
#include <map>

// ============================================================
// mmu.h — Unidad de Gestión de Memoria (MMU) simulada
// Paginación bajo demanda con reemplazo LOCAL (FIFO o LRU).
// La MMU NO toca el PCB: se enlaza con él solo por el PID.
// Todas las funciones se llaman con g_mutex tomado.
// ============================================================

// ---- Constantes de la arquitectura (fijas, ver enunciado §4.1) ----
const int RAM_KB             = 64;                  // RAM total
const int PAGE_KB            = 8;                   // tamaño de página = tamaño de marco
const int NUM_FRAMES         = RAM_KB / PAGE_KB;    // 8 marcos físicos (0..7)
const int MAX_FRAMES_PER_PROC = 3;                  // conjunto residente por proceso
const int MAX_PROC_KB        = RAM_KB;              // tamaño máximo de un proceso

// Política de reemplazo activa (se cambia con set_repl)
enum class ReplAlgo { FIFO, LRU };

// ---- RAM física: un Frame por cada marco ----
struct Frame {
    bool free;   // true = marco libre
    int  pid;    // dueño del marco (-1 si está libre)
    int  page;   // página lógica que contiene (-1 si está libre)
};

// ---- Tabla de páginas: una entrada por página lógica ----
struct PageTableEntry {
    int  frame         = -1;     // marco físico asignado (-1 = ninguno)
    bool present       = false;  // bit de presencia P
    int  load_tick     = -1;     // tick en que se cargó (lo usa FIFO)
    int  last_use_tick = -1;     // tick del último acceso (lo usa LRU)
};

// Tabla de páginas de un proceso, vinculada al PCB por el PID
struct PageTable {
    int pid          = 0;
    int size_kb      = 0;
    int total_pages  = 0;
    int frames_used  = 0;                     // marcos que ocupa ahora (máx. 3)
    std::vector<PageTableEntry> entries;      // entries[p] = página lógica p
    std::vector<int> ref_string;              // páginas que pedirá, una por tick
};

// ---- Historial: un evento por cada acceso a memoria ----
struct PageEvent {
    int  tick;          // tick de la MMU (base 1)
    int  pid;
    int  page;          // página referenciada
    bool hit;           // true = PAGE HIT, false = PAGE FAULT
    int  frame;         // marco donde quedó la página
    int  victim_page;   // página expulsada (-1 si no hubo reemplazo)
    int  victim_pid;    // dueño de la página expulsada (normalmente el mismo pid)
    bool quota_full;    // true si el proceso ya tenía sus 3 marcos al fallar
    ReplAlgo algo;      // política activa en ese tick (por si cambian set_repl)
};

// ---- Estado global de la MMU ----
extern Frame                    g_ram[NUM_FRAMES];
extern ReplAlgo                 g_repl;
extern std::map<int, PageTable> g_page_tables;   // PID -> tabla de páginas
extern std::vector<PageEvent>   g_page_events;
extern int g_page_hits;
extern int g_page_faults;
extern int g_replacements;

// ---- Operaciones ----
int  pagesForSize(int kb);                                // ceil(kb / 8)
void mmuRegister(int pid, int size_kb, int burst);        // crea tabla + secuencia aleatoria
void mmuAccess(int pid, int index, int tick);             // un acceso (un tick de CPU)
void mmuRelease(int pid);                                 // libera los marcos del proceso
int  framesInUse();                                       // marcos ocupados en la RAM
