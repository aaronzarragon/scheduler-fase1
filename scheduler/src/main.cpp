#include <iostream>
#include <pthread.h>
#include <cstdlib>
#include <ctime>
#include "shared_state.h"
#include "cli.h"
#include "scheduler.h"
#ifdef WITH_GUI
#include "gui.h"
#endif

// ============================================================
// main.cpp — Punto de entrada
// Crea dos hilos POSIX:
//   1. Hilo CLI   — entrada/salida interactiva
//   2. Hilo Motor — planificación de CPU (scheduling engine)
// ============================================================

int main() {
    // Semilla del generador aleatorio: la MMU lo usa para las secuencias de referencias
    srand(time(nullptr));

    pthread_t tid_cli, tid_sched;

    // Crear hilo motor (scheduler) primero — arranca en espera
    if (pthread_create(&tid_sched, nullptr, schedulerThread, nullptr) != 0) {
        std::cerr << "[FATAL]: No se pudo crear el hilo de scheduling.\n";
        return 1;
    }

    // Crear hilo CLI
    if (pthread_create(&tid_cli, nullptr, cliThread, nullptr) != 0) {
        std::cerr << "[FATAL]: No se pudo crear el hilo CLI.\n";
        return 1;
    }

#ifdef WITH_GUI
    // BONUS: la ventana gráfica corre en el hilo principal (que si no, solo esperaría).
    // Termina al cerrar la ventana o cuando el usuario escribe exit en la CLI.
    guiRun();
#endif

    // Esperar a que el hilo CLI termine (el usuario escribió exit o EOF)
    pthread_join(tid_cli, nullptr);

    // Señalizar salida si no se hizo ya
    pthread_mutex_lock(&g_mutex);
    g_exit    = true;
    g_running = false;
    pthread_mutex_unlock(&g_mutex);

    pthread_join(tid_sched, nullptr);

    // Destruir mutex
    pthread_mutex_destroy(&g_mutex);

    std::cout << "[OK] Simulación finalizada limpiamente.\n";
    return 0;
}
