#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"


    void proces_klient(int semid, int shmid, int msgid, int nr_klienta) {
    pid_t moj_pid = getpid();

    //Losowanie
    srand(time(NULL) + moj_pid);
    
    printf("[KLIENT %d PID:%d] START\n", nr_klienta, moj_pid);
    
    //Logika klienta
    printf("[KLIENT %d] Próbuję wejść do sklepu...\n", nr_klienta);
    
    P(semid, 0);  // Semafor[0] = miejsca w sklepie
    
    PamiecDzielona* shm = dolacz_pamiec(shmid);
    
    P(semid, 1);  // zamykam dostęp do pamięci
    shm->klienci_w_sklepie++;
    int ile_klientow = shm->klienci_w_sklepie;
    V(semid, 1);  // otwieram dostęp - gdyby nie to ot zawsze 0 na start
    
    printf("[KLIENT %d] WSZEDŁEM! (W sklepie: %d klientów)\n", nr_klienta, ile_klientow);

    //Lista zakupow
    int liczba_produktow = (rand() % (MAX_PRODUKTOW - MIN_PRODUKTOW + 1)) + MIN_PRODUKTOW;
    printf("[KLIENT %d] Mam %d produktów do kupienia.\n", nr_klienta, liczba_produktow);

    Kategoria koszyk[10];
    bool ma_alkohol = false;

    for (int i =0; i<liczba_produktow; i++){
        koszyk[i]= rand()%6; //losuje kategorie produktu
        if (koszyk[i] == ALKOHOL){
            ma_alkohol = true;
    }

    // Wypisywanie nazw kategorii
        const char* nazwy[] = {"OWOCE", "WARZYWA", "PIECZYWO", "NABIAŁ", "ALKOHOL", "WĘDLINY"};
        printf("  [%d] %s\n", i+1, nazwy[koszyk[i]]);
    }
    
    if (ma_alkohol) {
        printf("[KLIENT %d] Potrzebna weryfikacja!\n", nr_klienta);
    }

    //Zakupy (symulacja)
    int czas_zakupow = 2 + rand() % 4;  // 2-5 sekund
    printf("[KLIENT %d] Robię zakupy przez %d sekund...\n", nr_klienta, czas_zakupow);
    sleep(czas_zakupow);
    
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
