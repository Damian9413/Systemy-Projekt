#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <stdbool.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

// Globalne zmienne dla sygnalow
int global_semid;
int global_shmid;
PamiecDzielona* global_shm;

// SYGNAL 1 - Otworz kase #2
void sygnal1(int sig) {
    printf("\n[KIEROWNIK] SYGNAL 1: Otwieram kase stacjonarna #2\n");
    
    P(global_semid, 1);
    if (!global_shm->kasy_stacjonarne[1].otwarta) {
        global_shm->kasy_stacjonarne[1].otwarta = true;
        printf("[KIEROWNIK] Kasa #2 OTWARTA\n");
    } else {
        printf("[KIEROWNIK] Kasa #2 juz byla otwarta\n");
    }
    V(global_semid, 1);
}

// SYGNAL 2 - Zamknij kase #2
void sygnal2(int sig) {
    printf("\n[KIEROWNIK] SYGNAL 2: Zamykam kase stacjonarna #2\n");
    
    P(global_semid, 1);
    if (global_shm->kasy_stacjonarne[1].otwarta) {
        global_shm->kasy_stacjonarne[1].otwarta = false;
        printf("[KIEROWNIK] Kasa #2 ZAMKNIETA\n");
    } else {
        printf("[KIEROWNIK] Kasa #2 juz byla zamknieta\n");
    }
    V(global_semid, 1);
}

// SYGNAL 3 - Ewakuacja
void sygnal3(int sig) {
    printf("\n[KIEROWNIK] SYGNAL 3: EWAKUACJA!\n");
    
    P(global_semid, 1);
    global_shm->ewakuacja = true;
    V(global_semid, 1);
    
    printf("[KIEROWNIK] Wszyscy musza opuscic sklep!\n");
}

void proces_kierownik(int semid, int shmid, int msgid) {
    pid_t moj_pid = getpid();
    printf("[KIEROWNIK PID:%d] Rozpoczynam prace\n", moj_pid);
    printf("[KIEROWNIK] Komendy:\n");
    printf("  kill -SIGUSR1 %d  -> Otworz kase #2\n", moj_pid);
    printf("  kill -SIGUSR2 %d  -> Zamknij kase #2\n", moj_pid);
    printf("  kill -SIGTERM %d  -> Ewakuacja\n", moj_pid);
    
    // Ustaw globalne zmienne
    global_semid = semid;
    global_shmid = shmid;
    global_shm = dolacz_pamiec(shmid);
    
    // Zarejestruj handlery sygnalow
    signal(SIGUSR1, sygnal1);
    signal(SIGUSR2, sygnal2);
    signal(SIGTERM, sygnal3);
    
    // Petla glowna
    while (true) {
        // Sprawdz flagi
        if (global_shm->ewakuacja || global_shm->sklep_zamkniety) {
            printf("[KIEROWNIK] %s - koncze prace\n",
                   global_shm->ewakuacja ? "Ewakuacja" : "Sklep zamkniety");
            break;
        }
        
        // Raport co 5 sekund
        P(global_semid, 1);
        int klienci = global_shm->klienci_w_sklepie;
        bool kasa1 = global_shm->kasy_stacjonarne[0].otwarta;
        bool kasa2 = global_shm->kasy_stacjonarne[1].otwarta;
        V(global_semid, 1);
        
        printf("[KIEROWNIK] Stan: %d klientow, kasa#1: %s, kasa#2: %s\n",
               klienci,
               kasa1 ? "OTWARTA" : "ZAMKNIETA",
               kasa2 ? "OTWARTA" : "ZAMKNIETA");
        
        sleep(5);
    }
    
    odlacz_pamiec(global_shm);
    printf("[KIEROWNIK] Zakonczylem prace\n");
}