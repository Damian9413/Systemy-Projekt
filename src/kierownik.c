// src/kierownik.c
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

int semid;
PamiecDzielona* shm;
volatile sig_atomic_t working = 1;
volatile sig_atomic_t ewakuacja_wywolana = 0;  // czy zakończenie przez ewakuację

// Sygnał 1: Otwórz Kasę 2 (SIGUSR1)
void handler_otworz(int sig) {
    (void)sig;
    if (shm) {
        P(semid, 1);
        shm->kasy_stacjonarne[1].otwarta = true;
        V(semid, 1);
    }
}

// Sygnał 2: Zamknij Kasę 2 (SIGUSR2)
void handler_zamknij(int sig) {
    (void)sig;
    if (shm) {
        P(semid, 1);
        shm->kasy_stacjonarne[1].otwarta = false;
        V(semid, 1);
    }
}

// Sygnał 3: Ewakuacja (SIGALRM lub SIGTERM)
void handler_ewakuacja(int sig) {
    (void)sig;
    if (shm) {
        P(semid, 1);
        shm->ewakuacja = true;
        V(semid, 1);
        ewakuacja_wywolana = 1;  // zapamiętaj że to ewakuacja
        working = 0;
    }
}

int main(int argc, char *argv[]) {
    if (argc != 4) return 1;

    semid = atoi(argv[1]);
    int shmid = atoi(argv[2]);
    
    shm = dolacz_pamiec(shmid);

    // Rejestracja sygnałów
    struct sigaction sa;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sa.sa_handler = handler_otworz;
    sigaction(SIGUSR1, &sa, NULL);

    sa.sa_handler = handler_zamknij;
    sigaction(SIGUSR2, &sa, NULL);

    // Sygnał "Ewakuacja" (Sygnał 3) - SIGALRM i SIGTERM
    sa.sa_handler = handler_ewakuacja;
    sigaction(SIGALRM, &sa, NULL); 
    sigaction(SIGTERM, &sa, NULL); // SIGTERM też uruchamia ewakuację

    while (working) {
        sleep(1);
    }

    // TYLKO przy ewakuacji - powiadom main żeby też się zakończył
    if (ewakuacja_wywolana) {
        kill(getppid(), SIGTERM);
    }

    odlacz_pamiec(shm);
    return 0;
}