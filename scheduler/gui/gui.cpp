// ============================================================
// gui.cpp — Ventana gráfica de la memoria (BONUS) con Raylib
//
// Idea: en cada cuadro (30 por segundo)
//   1. se toma g_mutex, se COPIA el estado que hay que dibujar
//      y se suelta el mutex enseguida (foto = Snapshot);
//   2. se dibuja la foto sin el mutex tomado.
// Así la ventana nunca frena al motor ni a la CLI más de lo que
// tarda una copia pequeña.
//
// Interacción: ESPACIO = start/pause, F = FIFO, L = LRU,
//              clic en un proceso = ver su tabla de páginas.
// Los textos van sin tildes porque la fuente por defecto de
// Raylib no las trae todas.
// ============================================================

#include <cstdio>
#include <string>
#include <vector>
#include "raylib.h"
#include "gui.h"
#include "shared_state.h"
#include "mmu.h"

// ---- Foto del estado compartido (copia hecha con el mutex) ----
struct ProcView {
    int          pid;
    std::string  name;
    ProcessState state;
    int          remaining;   // ráfaga restante
};

struct Snapshot {
    Frame                  ram[NUM_FRAMES];
    int                    clock = 0;
    bool                   running = false;
    SchedAlgo              algo = SchedAlgo::RR;
    int                    quantum = 0;
    ReplAlgo               repl = ReplAlgo::FIFO;
    std::vector<ProcView>  procs;
    bool                   has_table = false;   // ¿hay proceso para mostrar su tabla?
    PageTable              table;
    std::vector<PageEvent> last_events;         // últimos eventos (el más nuevo al final)
    int                    hits = 0, faults = 0, replacements = 0;
    bool                   exit_requested = false;   // el usuario escribió exit en la CLI
};

const int MAX_EVENTS_SHOWN = 8;

// Toma la foto. Si selected_pid es -1, muestra la tabla del proceso RUNNING.
static Snapshot takeSnapshot(int selected_pid) {
    Snapshot s;
    pthread_mutex_lock(&g_mutex);

    for (int i = 0; i < NUM_FRAMES; i++) s.ram[i] = g_ram[i];
    s.clock   = g_clock;
    s.running = g_running;
    s.algo    = g_algo;
    s.quantum = g_quantum;
    s.repl    = g_repl;

    int table_pid = selected_pid;
    for (const PCB& p : g_processes) {
        s.procs.push_back({p.pid, p.name, p.state, p.burst_remaining});
        if (selected_pid == -1 && p.state == ProcessState::RUNNING) table_pid = p.pid;
    }

    auto it = g_page_tables.find(table_pid);
    if (it != g_page_tables.end()) {
        s.has_table = true;
        s.table     = it->second;
    }

    int n = (int)g_page_events.size();
    int first = (n > MAX_EVENTS_SHOWN) ? n - MAX_EVENTS_SHOWN : 0;
    for (int i = first; i < n; i++) s.last_events.push_back(g_page_events[i]);

    s.hits         = g_page_hits;
    s.faults       = g_page_faults;
    s.replacements = g_replacements;
    s.exit_requested = g_exit;

    pthread_mutex_unlock(&g_mutex);
    return s;
}

// ---- Ayudas de dibujo ------------------------------------------

// Un color fijo por PID, para reconocer cada proceso en la RAM
static Color colorForPid(int pid) {
    static const Color palette[] = { SKYBLUE, ORANGE, LIME, PINK, GOLD, VIOLET, BEIGE, YELLOW };
    return palette[pid % 8];
}

static std::string nameOf(const Snapshot& s, int pid) {
    for (const ProcView& p : s.procs)
        if (p.pid == pid) return p.name;
    return "?";
}

static const char* stateText(ProcessState st) {
    switch (st) {
        case ProcessState::NEW:        return "NEW";
        case ProcessState::READY:      return "READY";
        case ProcessState::RUNNING:    return "RUNNING";
        case ProcessState::BLOCKED:    return "BLOCKED";
        case ProcessState::TERMINATED: return "TERMINATED";
    }
    return "?";
}

static const char* replText(ReplAlgo r) { return (r == ReplAlgo::FIFO) ? "FIFO" : "LRU"; }

// ---- Paneles ---------------------------------------------------

// Barra superior: reloj, algoritmos y estado del motor
static void drawHeader(const Snapshot& s) {
    DrawText("Simulador de Kernel - Memoria Paginada", 20, 12, 24, DARKBLUE);
    std::string cpu = (s.algo == SchedAlgo::RR)
                      ? TextFormat("RR (q=%d)", s.quantum) : "SRTF";
    DrawText(TextFormat("Tick: %d   |   CPU: %s   |   Reemplazo: %s   |   Motor: %s",
                        s.clock, cpu.c_str(), replText(s.repl),
                        s.running ? "CORRIENDO" : "PAUSADO"),
             20, 44, 18, s.running ? DARKGREEN : MAROON);
}

// Los 8 marcos de la RAM, coloreados por proceso.
// El marco del último acceso se resalta: verde = HIT, rojo = FAULT.
static void drawRam(const Snapshot& s) {
    const int x = 20, y0 = 90, w = 270, h = 52, gap = 6;
    DrawText("RAM fisica: 64 KB (8 marcos)", x, y0 - 22, 16, BLACK);

    int hl_frame = -1;   // marco a resaltar
    bool hl_hit  = false;
    if (!s.last_events.empty() && s.last_events.back().tick == s.clock) {
        const PageEvent& last = s.last_events.back();
        // solo si la página sigue en ese marco (si el proceso terminó, el marco ya está libre)
        if (!s.ram[last.frame].free && s.ram[last.frame].pid == last.pid) {
            hl_frame = last.frame;
            hl_hit   = last.hit;
        }
    }

    for (int i = 0; i < NUM_FRAMES; i++) {
        int y = y0 + i * (h + gap);
        const Frame& f = s.ram[i];
        Color fill = f.free ? LIGHTGRAY : colorForPid(f.pid);
        DrawRectangle(x, y, w, h, fill);
        DrawRectangleLines(x, y, w, h, DARKGRAY);
        if (i == hl_frame)
            DrawRectangleLinesEx({(float)x - 3, (float)y - 3, (float)w + 6, (float)h + 6},
                                 3, hl_hit ? GREEN : RED);

        DrawText(TextFormat("Marco %d  [%d-%d KB]", i, i * PAGE_KB, (i + 1) * PAGE_KB),
                 x + 8, y + 6, 14, DARKGRAY);
        if (f.free)
            DrawText("LIBRE", x + 8, y + 26, 18, GRAY);
        else
            DrawText(TextFormat("PID %d (%s) - Pag %d", f.pid, nameOf(s, f.pid).c_str(), f.page),
                     x + 8, y + 26, 18, BLACK);
    }

    // Barra de ocupación
    int used = 0;
    for (int i = 0; i < NUM_FRAMES; i++) if (!s.ram[i].free) used++;
    int yb = y0 + NUM_FRAMES * (h + gap) + 4;
    DrawRectangle(x, yb, w, 16, LIGHTGRAY);
    DrawRectangle(x, yb, w * used / NUM_FRAMES, 16, DARKBLUE);
    DrawText(TextFormat("Marcos ocupados: %d / %d (%.2f%%)", used, NUM_FRAMES,
                        100.0 * used / NUM_FRAMES), x, yb + 20, 16, BLACK);
}

// Lista de procesos. Devuelve el PID clicado (o -2 si no hubo clic).
static int drawProcesses(const Snapshot& s, int selected_pid) {
    const int x = 320, y0 = 90, w = 350, h = 26;
    DrawText("Procesos (clic para ver su tabla)", x, y0 - 22, 16, BLACK);

    int clicked = -2;
    Vector2 mouse = GetMousePosition();
    for (size_t i = 0; i < s.procs.size() && i < 10; i++) {
        const ProcView& p = s.procs[i];
        Rectangle r = {(float)x, (float)(y0 + i * h), (float)w, (float)h - 2};
        bool selected = (p.pid == selected_pid);
        DrawRectangleRec(r, selected ? Fade(DARKBLUE, 0.15f) : RAYWHITE);
        DrawRectangle(x + 4, (int)r.y + 5, 14, 14, colorForPid(p.pid));
        Color c = (p.state == ProcessState::RUNNING) ? DARKGREEN : BLACK;
        int ty = (int)r.y + 5;
        DrawText(TextFormat("PID %d", p.pid), x + 26,  ty, 15, c);   // columnas en x fijas
        DrawText(p.name.c_str(),              x + 80,  ty, 15, c);
        DrawText(stateText(p.state),          x + 180, ty, 15, c);
        DrawText(TextFormat("rest=%d", p.remaining), x + 290, ty, 15, c);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, r))
            clicked = p.pid;
    }
    if (s.procs.size() > 10)
        DrawText(TextFormat("(+%d procesos mas, ver con ps en la CLI)", (int)s.procs.size() - 10),
                 x, y0 + 10 * h, 15, GRAY);
    if (s.procs.empty())
        DrawText("(no hay procesos: usa create o load)", x, y0, 15, GRAY);
    return clicked;
}

// Tabla de páginas del proceso elegido (o del RUNNING)
static void drawPageTable(const Snapshot& s) {
    const int x = 700, y0 = 90;
    if (!s.has_table) {
        DrawText("Tabla de paginas", x, y0 - 22, 16, BLACK);
        DrawText("(elige un proceso)", x, y0, 15, GRAY);
        return;
    }
    const PageTable& t = s.table;
    DrawText(TextFormat("Tabla de paginas - PID %d (%s)", t.pid, nameOf(s, t.pid).c_str()),
             x, y0 - 22, 16, BLACK);
    DrawText(TextFormat("%d KB | %d paginas | marcos %d/%d", t.size_kb, t.total_pages,
                        t.frames_used, MAX_FRAMES_PER_PROC), x, y0, 15, DARKGRAY);
    // Columnas en posiciones x fijas (la fuente no es monoespaciada)
    const int col[5] = { x, x + 50, x + 115, x + 155, x + 225 };
    const char* titles[5] = { "Pag", "Marco", "P", "Carga", "Uso" };
    for (int c = 0; c < 5; c++) DrawText(titles[c], col[c], y0 + 24, 15, BLACK);

    for (int i = 0; i < t.total_pages; i++) {
        const PageTableEntry& e = t.entries[i];
        int y = y0 + 46 + i * 22;
        Color c = e.present ? DARKGREEN : GRAY;
        DrawText(TextFormat("%d", i), col[0], y, 15, c);
        if (e.present) {
            DrawText(TextFormat("%d", e.frame),         col[1], y, 15, c);
            DrawText("1",                               col[2], y, 15, c);
            DrawText(TextFormat("%d", e.load_tick),     col[3], y, 15, c);
            DrawText(TextFormat("%d", e.last_use_tick), col[4], y, 15, c);
        } else {
            DrawText("-", col[1], y, 15, c);
            DrawText("0", col[2], y, 15, c);
            DrawText("No cargada", col[3], y, 15, c);
        }
    }
}

// Últimos eventos de memoria y resumen
static void drawEvents(const Snapshot& s) {
    const int x = 320, y0 = 400;
    DrawText("Ultimos accesos a memoria", x, y0, 16, BLACK);
    for (size_t i = 0; i < s.last_events.size(); i++) {
        const PageEvent& e = s.last_events[i];
        std::string line;
        if (e.hit)
            line = TextFormat("[Tick %d] PID %d Pag %d: HIT en Marco %d", e.tick, e.pid, e.page, e.frame);
        else if (e.victim_page == -1)
            line = TextFormat("[Tick %d] PID %d Pag %d: FAULT -> Marco %d", e.tick, e.pid, e.page, e.frame);
        else
            line = TextFormat("[Tick %d] PID %d Pag %d: FAULT -> %s saca Pag %d (PID %d) del Marco %d",
                              e.tick, e.pid, e.page, replText(e.algo), e.victim_page, e.victim_pid, e.frame);
        DrawText(line.c_str(), x, y0 + 22 + (int)i * 20, 15, e.hit ? DARKGREEN : MAROON);
    }

    int total = s.hits + s.faults;
    double hit_pct = total ? 100.0 * s.hits / total : 0.0;
    DrawText(TextFormat("Referencias: %d   Hits: %d (%.2f%%)   Faults: %d   Reemplazos: %d",
                        total, s.hits, hit_pct, s.faults, s.replacements),
             x, y0 + 22 + MAX_EVENTS_SHOWN * 20 + 8, 16, DARKBLUE);
}

// ---- Acciones del teclado (iguales a start/pause/set_repl) ----
static void handleKeys() {
    if (IsKeyPressed(KEY_SPACE)) {
        pthread_mutex_lock(&g_mutex);
        g_running = !g_running;
        pthread_mutex_unlock(&g_mutex);
    }
    if (IsKeyPressed(KEY_F)) {
        pthread_mutex_lock(&g_mutex);
        g_repl = ReplAlgo::FIFO;
        pthread_mutex_unlock(&g_mutex);
    }
    if (IsKeyPressed(KEY_L)) {
        pthread_mutex_lock(&g_mutex);
        g_repl = ReplAlgo::LRU;
        pthread_mutex_unlock(&g_mutex);
    }
}

// ---- Bucle principal de la ventana -----------------------------
void guiRun() {
    SetTraceLogLevel(LOG_WARNING);   // que Raylib no ensucie la consola de la CLI
    InitWindow(1180, 640, "Simulador de Kernel - Gestion de Memoria (Fase II)");
    if (!IsWindowReady()) {          // p. ej. no hay pantalla (DISPLAY) disponible
        printf("[AVISO]: No se pudo abrir la ventana grafica. La CLI sigue funcionando.\n");
        return;
    }
    SetTargetFPS(30);

    // Nota: si la CLI termina por fin de archivo (EOF) en vez de exit, la ventana
    // sigue abierta hasta que se cierre (con la X o ESC); luego el programa termina.
    int selected_pid = -1;   // -1 = seguir al proceso RUNNING
    while (!WindowShouldClose()) {   // ESC o la X cierran la ventana
        handleKeys();
        Snapshot s = takeSnapshot(selected_pid);
        if (s.exit_requested) break;

        BeginDrawing();
        ClearBackground(RAYWHITE);
        drawHeader(s);
        drawRam(s);
        int clicked = drawProcesses(s, selected_pid);
        drawPageTable(s);
        drawEvents(s);
        DrawText("ESPACIO: start/pause   F: FIFO   L: LRU   Clic: elegir proceso (otra vez: seguir RUNNING)   "
                 "ESC: cerrar ventana (la simulacion sigue en la CLI)", 20, 612, 15, DARKGRAY);
        EndDrawing();

        // Clic en un proceso = ver su tabla; clic otra vez en el mismo = volver a seguir al RUNNING
        if (clicked != -2) selected_pid = (clicked == selected_pid) ? -1 : clicked;
    }
    CloseWindow();
}
