#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <stdbool.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

// Globalne zmienne dla sygnałów
int global_semid;
int global_shmid;
PamiecDzielona* global_shm;


// SYGNAŁ 1 - Otwórz kasę

void sygnal1(int sig) {
    printf("\n[KIEROWNIK] Otrzymano sygnał 1: Otwieram kasę stacjonarną #2.\n");

    P(global_semid, 1); 

    if (!global_shm->kasy_stacjonarne[1].otwarta) {
        global_shm->kasy_stacjonarne[1].otwarta = true;
        printf("[KIEROWNIK] Kasa stacjonarna #2 OTWARTA\n");
    } else {
        printf("[KIEROWNIK] Kasa stacjonarna #2 już była otwarta\n");
    }
    
    V(global_semid, 1);
}


// SYGNAŁ 2 - Zamknij kasę

void sygnal2(int sig) {
    printf("\n[KIEROWNIK] Otrzymano sygnał 2: Zamykam kasę stacjonarną #2.\n");
    
    P(global_semid, 1);

    if (global_shm->kasy_stacjonarne[1].otwarta) {
        global_shm->kasy_stacjonarne[1].otwarta = false;
        printf("[KIEROWNIK] Kasa stacjonarna #2 ZAMKNIĘTA\n");
    } else {
        printf("[KIEROWNIK] Kasa stacjonarna #2 już była zamknięta\n");
    }
    
    V(global_semid, 1);
}


// SYGNAŁ 3 - Ewakuacja

void sygnal3(int sig) {
    printf("\n[KIEROWNIK] Otrzymałem SIGTERM - EWAKUACJA!\n");
    
    P(global_semid, 1);
    global_shm->ewakuacja = true;
    V(global_semid, 1);
    
    printf("[KIEROWNIK] Wszyscy muszą opuścić sklep!\n");
}

//Proces kiero 

void proces_kierownik(int semid, int shmid, int msgid) {
    pid_t moj_pid = getpid();
    printf("[KIEROWNIK PID:%d] Rozpoczynam pracę\n", moj_pid);
    printf("[KIEROWNIK] Wyślij mi sygnały:\n");
    printf("  kill -SIGUSR1 %d  → Otwórz kasę #2\n", moj_pid);
    printf("  kill -SIGUSR2 %d  → Zamknij kasę #2\n", moj_pid);
    printf("  kill -SIGTERM %d  → Ewakuacja\n", moj_pid);
    
    // UGlobalne zmienne dla obsługi sygnałów
    global_semid = semid;
    global_shmid = shmid;
    global_shm = dolacz_pamiec(shmid);
    
    signal(SIGUSR1, sygnal1);
    signal(SIGUSR2, sygnal2);
    signal(SIGTERM, sygnal3);

    // Pętla główna - czekaj na sygnały
    while (true) {
        // czy ewakuacja
        if (global_shm->ewakuacja) {
            printf("[KIEROWNIK] Ewakuacja aktywna - kończę pracę\n");
            break;
        }
        
        // Raportuj stan co 5 sekund
        P(global_semid, 1);
        int klienci = global_shm->klienci_w_sklepie;
        bool kasa2_otwarta = global_shm->kasy_stacjonarne[1].otwarta;
        V(global_semid, 1);
        
        printf("[KIEROWNIK] Stan: %d klientów, kasa #2: %s\n", 
               klienci, kasa2_otwarta ? "OTWARTA" : "ZAMKNIĘTA");
        
        sleep(5);
    }
    
    odlacz_pamiec(global_shm);
    printf("[KIEROWNIK] Zakończyłem pracę\n");
}