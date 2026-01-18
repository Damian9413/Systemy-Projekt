#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"


    void proces_klient(int semid, int shmid, int msgid, int nr_klienta) {
    pid_t moj_pid = getpid();
    
    printf("[KLIENT %d PID:%d] START\n", nr_klienta, moj_pid);
    
    //Logika klienta
    printf("[KLIENT %d] Próbuję wejść do sklepu...\n", nr_klienta);
    
    P(semid, 0);  // Semafor[0] = miejsca w sklepie
    
    PamiecDzielona* shm = dolacz_pamiec(shmid);
    
    P(semid, 1);  // zamykam dostęp do pamięci
    shm->klienci_w_sklepie++;
    int ile_klientow = shm->klienci_w_sklepie;
    V(semid, 1);  // otwieram dostęp - gdyby nie to ot zawsze 0 na start
    
    printf("[KLIENT %d] WSZEDŁEM! (W sklepie: %d klientów)\n", 
           nr_klienta, ile_klientow);

    //Zakupy (symulacja)
    printf("[KLIENT %d] Robię zakupy przez 3 sekundy...\n", nr_klienta);
    sleep(3);
    
    printf("[KLIENT %d] Zakupy zrobione!\n", nr_klienta);

    //Wychodze ze sklepu
    printf("[KLIENT %d] Wychodzę ze sklepu\n", nr_klienta);
    
    P(semid, 1);  // MUTEX
    shm->klienci_w_sklepie--;
    int ile_zostalo = shm->klienci_w_sklepie;
    V(semid, 1);  // MUTEX
    
    V(semid, 0);  // Zwalniam miejsce w sklepie
    
    printf("[KLIENT %d] ✓ WYSZEDŁEM (Zostało: %d klientów)\n", nr_klienta, ile_zostalo);
    
    // Odłączam pamięć
    odlacz_pamiec(shm);
    
    printf("[KLIENT %d] KONIEC\n", nr_klienta);
    }
