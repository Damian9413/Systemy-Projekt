#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"


    int znajdz_wolna_kase(int semid, PamiecDzielona *shm){
        P(semid, 1); //Zamykam dostep do pamieci

        for(int i = 0; i< KASY_SAMOOBSLUGA; i++){
            if (shm->kasy_samo[i].czynna && !shm->kasy_samo[i].zajeta && !shm->kasy_samo[i].zablokowana){
                shm->kasy_samo[i].zajeta = true;
                printf("Znalazłem kasę o ID: %d\n", shm->kasy_samo[i].id);
                shm->kasy_samo[i].obslugiwany_klient = getpid();
                V(semid, 1); //Otwieram dostep do pamieci
                return i+1 ;
            }
        }
        V(semid, 1); //Otwieram dostep do pamieci
        return -1; //Error
    }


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
    
    printf("[KLIENT %d] Idę do kasy samoobsługowej...\n", nr_klienta);
    
    // Czekam na wolną kasę
    P(semid, 2);  // Semafor[2] = wolne kasy samo (początkowo 6)
    
    // Znajdź KONKRETNĄ kasę i zajmij ją
    int moja_kasa = znajdz_wolna_kase(semid, shm);
    
    if (moja_kasa == -1) {
        printf("[KLIENT %d]BŁĄD: Nie znaleziono kasy!\n", nr_klienta);
        V(semid, 2);  // Zwolnij semafor
        odlacz_pamiec(shm);
        return;
    }
    
    printf("[KLIENT %d] ✓ Zajmuję kasę #%d\n", nr_klienta, moja_kasa);
    
    printf("[KLIENT %d] Kasowanie produktów...\n", nr_klienta);
    sleep(liczba_produktow * 1);  // 1 sekunda na produkt
    
    printf("[KLIENT %d] Zapłacono!\n", nr_klienta);
    
    // Zwalniam KONKRETNĄ kasę
    P(semid, 1);  // MUTEX
    shm->kasy_samo[moja_kasa].zajeta = false;
    shm->kasy_samo[moja_kasa].obslugiwany_klient = 0;
    V(semid, 1);  // MUTEX
    
    printf("[KLIENT %d] Zwolniłem kasę #%d\n", nr_klienta, moja_kasa);
    V(semid, 2);

    //Wychodze ze sklepu
    printf("[KLIENT %d] Wychodzę ze sklepu\n", nr_klienta);
    
    P(semid, 1);  // MUTEX
    shm->klienci_w_sklepie--;
    int ile_zostalo = shm->klienci_w_sklepie;
    V(semid, 1);  // MUTEX
    
    V(semid, 0);  // Zwalniam miejsce w sklepie
    
    printf("[KLIENT %d] WYSZEDŁEM (Zostało: %d klientów)\n", nr_klienta, ile_zostalo);
    
    // Odłączam pamięć
    odlacz_pamiec(shm);
    
    printf("[KLIENT %d] KONIEC\n", nr_klienta);
    }
