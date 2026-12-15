#include "mmu.h"
#include <cstdlib>

// ============================================================
// mmu.cpp — Paginación bajo demanda con reemplazo FIFO / LRU
// Todas las funciones se llaman con g_mutex tomado.
// ============================================================

// ---- Estado global (RAM vacía al arrancar) ----
Frame                    g_ram[NUM_FRAMES] = {
    {true, -1, -1}, {true, -1, -1}, {true, -1, -1}, {true, -1, -1},
    {true, -1, -1}, {true, -1, -1}, {true, -1, -1}, {true, -1, -1}
};
ReplAlgo                 g_repl = ReplAlgo::FIFO;
std::map<int, PageTable> g_page_tables;
std::vector<PageEvent>   g_page_events;
int g_page_hits    = 0;
int g_page_faults  = 0;
int g_replacements = 0;

// Páginas lógicas = kb / 8 redondeado hacia arriba (con enteros)
int pagesForSize(int kb) {
    return (kb + PAGE_KB - 1) / PAGE_KB;
}

// Crea la tabla de páginas (todo con P=0) y la secuencia de referencias:
// una página aleatoria por cada tick de ráfaga.
void mmuRegister(int pid, int size_kb, int burst) {
    PageTable pt;
    pt.pid         = pid;
    pt.size_kb     = size_kb;
    pt.total_pages = pagesForSize(size_kb);
    pt.entries.assign(pt.total_pages, PageTableEntry());
    for (int i = 0; i < burst; i++)
        pt.ref_string.push_back(rand() % pt.total_pages);
    g_page_tables[pid] = pt;
}

// Primer marco libre de la RAM, o -1 si está llena
static int findFreeFrame() {
    for (int f = 0; f < NUM_FRAMES; f++)
        if (g_ram[f].free) return f;
    return -1;
}

// Valor que compara la política de reemplazo: gana (sale) el MENOR.
// FIFO: tick de carga (la que lleva más tiempo en RAM).
// LRU : tick de último uso (la usada hace más tiempo).
static int replKey(const PageTableEntry& e) {
    return (g_repl == ReplAlgo::FIFO) ? e.load_tick : e.last_use_tick;
}

// Elige la víctima entre las páginas residentes del PID (reemplazo LOCAL).
// Devuelve el número de página, o -1 si el proceso no tiene ninguna residente.
static int pickVictimOf(PageTable& pt) {
    int victim = -1;
    int best = 0;
    for (int p = 0; p < pt.total_pages; p++) {
        const PageTableEntry& e = pt.entries[p];
        if (!e.present) continue;
        int key = replKey(e);
        if (victim == -1 || key < best) {
            victim = p;
            best = key;
        }
    }
    return victim;
}

// Caso borde: la RAM está llena y el proceso no tiene marcos propios
// (otros procesos ocupan los 8). Para no bloquearlo, se le quita un marco
// a otro proceso usando la misma política sobre toda la RAM.
// Devuelve el marco elegido; deja la página víctima con P=0.
static int stealFrameFromOthers(int& victim_pid, int& victim_page) {
    int best_frame = -1, best = 0;
    for (int f = 0; f < NUM_FRAMES; f++) {
        const PageTableEntry& e = g_page_tables.at(g_ram[f].pid).entries[g_ram[f].page];
        int key = replKey(e);
        if (best_frame == -1 || key < best) {
            best_frame = f;
            best = key;
        }
    }
    victim_pid  = g_ram[best_frame].pid;
    victim_page = g_ram[best_frame].page;
    PageTable& owner = g_page_tables.at(victim_pid);
    owner.entries[victim_page] = PageTableEntry();   // P=0, sin marco
    owner.frames_used--;
    return best_frame;
}

// Un acceso a memoria (un tick de CPU del proceso `pid`).
// `index` = burst_initial - burst_remaining; `tick` = tick de la MMU (base 1).
void mmuAccess(int pid, int index, int tick) {
    auto it = g_page_tables.find(pid);
    if (it == g_page_tables.end()) return;            // proceso sin tabla: nada que hacer
    PageTable& pt = it->second;
    if (index < 0 || index >= (int)pt.ref_string.size()) return;

    int page = pt.ref_string[index];
    PageTableEntry& e = pt.entries[page];
    PageEvent ev = {tick, pid, page, false, -1, -1, -1, false, g_repl};

    if (e.present) {
        // PAGE HIT: la página ya está en RAM
        g_page_hits++;
        ev.hit = true;
        ev.frame = e.frame;
    } else {
        // PAGE FAULT: hay que traer la página a un marco
        g_page_faults++;
        ev.quota_full = (pt.frames_used == MAX_FRAMES_PER_PROC);
        int frame = -1;
        if (pt.frames_used < MAX_FRAMES_PER_PROC)
            frame = findFreeFrame();

        if (frame != -1) {
            pt.frames_used++;                          // marco libre: sin reemplazo
        } else if (pt.frames_used > 0) {
            // Cuota llena (o RAM llena): reemplazo LOCAL, solo entre sus páginas
            int victim = pickVictimOf(pt);
            frame = pt.entries[victim].frame;
            pt.entries[victim] = PageTableEntry();     // la víctima pasa a P=0
            ev.victim_page = victim;
            ev.victim_pid  = pid;
            g_replacements++;
        } else {
            // Caso borde: 0 marcos propios y RAM llena (ver stealFrameFromOthers)
            frame = stealFrameFromOthers(ev.victim_pid, ev.victim_page);
            pt.frames_used++;
            g_replacements++;
        }

        // La página nueva ocupa el marco
        g_ram[frame].free = false;
        g_ram[frame].pid  = pid;
        g_ram[frame].page = page;
        e.frame   = frame;
        e.present = true;
        e.load_tick = tick;
        ev.frame = frame;
    }

    // El PDF pide actualizar el último uso en LRU; hacerlo SIEMPRE es equivalente
    // (FIFO no lo mira) y permite cambiar a LRU en caliente con datos correctos.
    e.last_use_tick = tick;
    g_page_events.push_back(ev);
}

// Al terminar el proceso: sus marcos vuelven a FREE y sus páginas a P=0
void mmuRelease(int pid) {
    for (int f = 0; f < NUM_FRAMES; f++) {
        if (!g_ram[f].free && g_ram[f].pid == pid)
            g_ram[f] = {true, -1, -1};
    }
    auto it = g_page_tables.find(pid);
    if (it == g_page_tables.end()) return;
    for (auto& e : it->second.entries) e = PageTableEntry();
    it->second.frames_used = 0;
}

// Cantidad de marcos ocupados (para el comando mem)
int framesInUse() {
    int n = 0;
    for (int f = 0; f < NUM_FRAMES; f++)
        if (!g_ram[f].free) n++;
    return n;
}
