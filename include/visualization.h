#ifndef VISUALIZATION_H
#define VISUALIZATION_H

#include "struktury.h"
#include <pthread.h>

// kolory ANSI
#define COLOR_RED     "\033[31m"
#define COLOR_GREEN   "\033[32m"
#define COLOR_YELLOW  "\033[33m"
#define COLOR_BLUE    "\033[34m"
#define COLOR_CYAN    "\033[36m"
#define COLOR_RESET   "\033[0m"
#define COLOR_BOLD    "\033[1m"

// watek wizualizacji
void* watek_wizualizacja(void* arg);

// funkcje rysowania
void clear_screen();
void draw_header(time_t czas_startu);
void draw_clients_info(PamiecDzielona* shm, int utworzonych);
void draw_selfservice_registers(PamiecDzielona* shm);
void draw_stationary_registers(PamiecDzielona* shm);
void draw_worker_threads(PamiecDzielona* shm);
void draw_statistics(PamiecDzielona* shm);
void draw_signals(PamiecDzielona* shm, pid_t kierownik_pid);
void draw_footer();

#endif
