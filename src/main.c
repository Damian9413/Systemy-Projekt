#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

// Globalne ID do sprzątania
int semid, shmid, msgid;

void cleanup() {
    printf("\n=== ZAMYKANIE SKLEPU ===\n");
    usun_semafory(semid);
    usun_pamiec(shmid);
    usun_kolejke(msgid);
}

int main() {
    printf("=== DYSKONT - START ===\n");
    
    // Inicjalizacja IPC
    semid = utworz_semafory();
    shmid = utworz_pamiec();
    msgid = utworz_kolejke();
    
    // Dołącz pamięć dzieloną
    PamiecDzielona* shm = dolacz_pamiec(shmid);
    
    // Inicjalizacja stanu
    shm->klienci_w_sklepie = 0;
    shm->kolejka_samo = 0;
    shm->czynne_kasy_samo = ZAWSZE_OTWARTE;
    shm->ewakuacja = false;

    //Staty
    shm->total_klienci_obsluzeni = 0;
    shm->total_produkty_sprzedane = 0;
    shm->total_weryfikacje_alkohol = 0;
    shm->total_blokady_kas = 0;
    shm->klienci_samoobsluga = 0;
    shm->klienci_stacjonarna = 0;
    
    // Inicjalizuj kasy samo
    for (int i = 0; i < KASY_SAMOOBSLUGA; i++) {
        shm->kasy_samo[i].id = i;
        shm->kasy_samo[i].czynna = (i < ZAWSZE_OTWARTE);
        shm->kasy_samo[i].zajeta = false;
        shm->kasy_samo[i].zablokowana = false;
    }
    
    // Inicjalizuj kasy stacjonarne
    for (int i = 0; i < KASY_STACJONARNE; i++) {
        shm->kasy_stacjonarne[i].id = i;
        shm->kasy_stacjonarne[i].otwarta = (i == 0); //tylko pierwsza otwarta
        shm->kasy_stacjonarne[i].klienci_w_kolejce = 0;
    }
    
    printf("\n=== STAN POCZĄTKOWY ===\n");
    printf("Kasy samoobsługowe czynne: %d/%d\n", 
           shm->czynne_kasy_samo, KASY_SAMOOBSLUGA);
    printf("Kasa stacjonarna #1: OTWARTA (zawsze)\n");
    printf("Kasa stacjonarna #2: zamknięta (tylko na sygnał)\n");
    
    // TODO: Tutaj będą fork() dla procesów
    // === DEKLARACJA FUNKCJI KLIENTA ===
    void proces_klient(int semid, int shmid, int msgid, int nr);
    void proces_pracownik(int semid, int shmid, int msgid);
    void proces_kierownik(int semid, int shmid, int msgid);

    //Uruchom kierownika
    printf("\nURUCHAMIAM KIEROWNIKA\n");
    pid_t kierownik_pid = fork();
    if (kierownik_pid == 0) {
        proces_kierownik(semid, shmid, msgid);
        exit(0);
    }
    printf("[MAIN] Kierownik uruchomiony, PID: %d\n", kierownik_pid);
    //Uruchom pracownika
    printf("\nURUCHAMIAM PRACOWNIKA\n");
    
    pid_t pracownik_pid = fork();
    if (pracownik_pid == 0) {
        proces_pracownik(semid, shmid, msgid);
        exit(0);
    }
    printf("[MAIN] Pracownik uruchomiony, PID: %d\n", pracownik_pid);
    
    sleep(1);  // Chwila na start 
    
    // === TEST: Trzech klientów ===
    printf("\nTWORZĘ 20 KLIENTÓW\n");
    
    for (int i = 1; i <= 20; i++) {
        pid_t pid = fork();
        
        if (pid == 0) {
            proces_klient(semid, shmid, msgid, i);
            exit(0);
        } else {
            printf("[MAIN] Stworzyłem klienta %d, PID: %d\n", i, pid);
        }
    }
    
    // Czekamy na wszystkich
    printf("[MAIN] Czekam na wszystkich klientów...\n");
    for (int i = 0; i < 20; i++) {
        wait(NULL);
    }
    printf("[MAIN] Wszyscy klienci zakończyli\n");

    // Zakończ pracownika (ewakuacja)
    printf("[MAIN] Kończę pracę pracownika...\n");
    shm->ewakuacja = true;
    
    Wiadomosc wake;
    wake.typ = MSG_WERYFIKACJA_WIEKU;
    wyslij_wiadomosc(msgid, &wake);
    
    wait(NULL);  // Czekaj na pracownika
    printf("[MAIN] Pracownik zakończył\n");

    wait(NULL);  // Czekaj na kierownika
    printf("[MAIN] Kierownik zakończył\n");

    printf("\n====== Raport koncowy ======\n");
    printf("Łączna liczba obsłużonych klientów: %d\n", shm->total_klienci_obsluzeni);
    printf("Łączna liczba sprzedanych produktów: %d\n", shm->total_produkty_sprzedane);
    printf("Średnio produktów/klient: %.2f\n", shm->total_klienci_obsluzeni > 0 ? 
           (float)shm->total_produkty_sprzedane / shm->total_klienci_obsluzeni : 0);
    printf("Liczba weryfikacji alkoholu: %d\n", shm->total_weryfikacje_alkohol);
    printf("Liczba blokad kas: %d\n", shm->total_blokady_kas);
    printf("Klienci korzystający z samoobsługi: %d\n", shm->klienci_samoobsluga);
    printf("Klienci korzystający z kasy stacjonarnej: %d\n", shm->klienci_stacjonarna);

    
    printf("\nNaciśnij Enter aby zakończyć...\n");
    getchar();
    
    // Sprzątanie
    odlacz_pamiec(shm);
    cleanup();
    
    return 0;
}