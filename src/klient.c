// src/klient.c
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>
#include <stdbool.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

int semid, msgid;
PamiecDzielona* shm;
volatile sig_atomic_t ewakuacja = 0;

void handler(int sig) {
    (void)sig;
    ewakuacja = 1;
}

int main(int argc, char *argv[]) {
    if (argc != 5) return 1;
    semid = atoi(argv[1]);
    int shmid = atoi(argv[2]);
    msgid = atoi(argv[3]);
    int id = atoi(argv[4]);

    srand(time(NULL) ^ getpid());
    signal(SIGTERM, handler);

    shm = dolacz_pamiec(shmid);

    // --- Wejście do sklepu ---
    // P(semid, 0) - semafor ograniczający liczbę osób (MAX_KLIENTOW)
    // Ale w utils/semafory.c semafor 0 to MAX_KLIENTOW.
    
    // Sprawdź czy sklep działa
    if (shm->sklep_zamkniety || shm->ewakuacja) { odlacz_pamiec(shm); return 0; }

    P(semid, 0); // Zajmij miejsce
    P(semid, 1); shm->klienci_w_sklepie++; V(semid, 1);

    time_t czas_start = time(NULL);

    // --- Zakupy ---
    int czas_zakupow = 3 + rand() % 5;
    for(int i=0; i<czas_zakupow; i++) {
        if (ewakuacja || shm->ewakuacja) goto wyjscie_awaryjne;
        sleep(1);
    }

    // Produkty
    int ilosc = MIN_PRODUKTOW + rand() % (MAX_PRODUKTOW - MIN_PRODUKTOW);
    bool alkohol = (rand() % 100 < 20); // 20% szans
    Kategoria koszyk[10];
    for(int i=0; i<ilosc; i++) koszyk[i] = (alkohol && i==0) ? ALKOHOL : (rand()%4);

    // --- Wybór kasy ---
    bool chce_stacjonarna = (rand() % 100 < 5); // 5%
    int wybrana_kasa_samo = -1;

    // Etykieta powrotu dla timeoutu
    wybor_kasy:
    
    if (chce_stacjonarna) {
        // --- Kasa Stacjonarna ---
        // --- Ścieżka Stacjonarna ---
        int nr_kasy = -1;
        bool k1_open = shm->kasy_stacjonarne[0].otwarta;
        bool k2_open = shm->kasy_stacjonarne[1].otwarta;
        int q1 = shm->kasy_stacjonarne[0].klienci_w_kolejce;
        int q2 = shm->kasy_stacjonarne[1].klienci_w_kolejce;

        if (k1_open && k2_open) {
            // Obie otwarte -> idź tam, gdzie mniejsza kolejka
            if (q1 <= q2) nr_kasy = 0;
            else nr_kasy = 1;
        } 
        else if (k1_open) {
            nr_kasy = 0; // Tylko 1 otwarta
        } 
        else if (k2_open) {
            nr_kasy = 1; // Tylko 2 otwarta
        }

        // Jeśli obie zamknięte, idź do samoobsługi
        if (nr_kasy == -1) { chce_stacjonarna = false; goto wybor_kasy; }
        P(semid, 1); shm->kasy_stacjonarne[nr_kasy].klienci_w_kolejce++; V(semid, 1);
        P(semid, 3 + nr_kasy); // Semafory 3 i 4 to kasy stacjonarne
        
        // Obsługa przy kasie
        if (ewakuacja || shm->ewakuacja) { V(semid, 3+nr_kasy); goto wyjscie_awaryjne; }
        sleep(ilosc * 0.5);
        if (alkohol) sleep(2); // Weryfikacja

        P(semid, 1);
        shm->kasy_stacjonarne[nr_kasy].klienci_w_kolejce--;
        shm->klienci_stacjonarna++;
        shm->total_klienci_obsluzeni++;
        shm->total_produkty_sprzedane += ilosc;
        V(semid, 1);

        V(semid, 3 + nr_kasy); // Zwolnij kasę
        zapisz_raport_zakupow(id, getpid(), koszyk, ilosc, alkohol, "STACJONARNA", nr_kasy+1, czas_start);

    } else {
        // --- Kasa Samoobsługowa ---
        P(semid, 1); shm->kolejka_samo++; V(semid, 1);
        
        time_t start_queue = time(NULL);
        
        while (wybrana_kasa_samo == -1) {
            if (ewakuacja || shm->ewakuacja) {
                 P(semid, 1); shm->kolejka_samo--; V(semid, 1);
                 goto wyjscie_awaryjne;
            }

            // Timeout
            if (difftime(time(NULL), start_queue) > MAX_CZAS_OCZEKIWANIA) {
                P(semid, 1); shm->kolejka_samo--; V(semid, 1);
                chce_stacjonarna = true; // Przejście do stacjonarnej
                goto wybor_kasy;
            }

            // Szukanie wolnej kasy (Semafor 2 zlicza wolne kasy, ale musimy znaleźć konkretne ID)
            // Uproszczenie: Czekamy na semaforze 2 (licznik wolnych kas)
            // P(semid, 2); 
            // UWAGA: Żeby uniknąć blokady przy timeoucie, lepiej robić polling z usleep
            // Zamiast P(semid, 2), sprawdzamy tablicę w mutexie
            
            P(semid, 1);
            for(int i=0; i<KASY_SAMOOBSLUGA; i++) {
                if (shm->kasy_samo[i].czynna && !shm->kasy_samo[i].zajeta && !shm->kasy_samo[i].zablokowana) {
                    shm->kasy_samo[i].zajeta = true;
                    shm->kasy_samo[i].obslugiwany_klient = getpid();
                    wybrana_kasa_samo = i;
                    shm->kolejka_samo--;
                    break;
                }
            }
            V(semid, 1);

            if (wybrana_kasa_samo == -1) usleep(100000); // 100ms
        }

        // Obsługa przy kasie samoobsługowej
        sleep(ilosc * 0.5);

        // Weryfikacja wieku
        if (alkohol) {
            Wiadomosc msg = {MSG_WERYFIKACJA_WIEKU, wybrana_kasa_samo, getpid(), "Wiek"};
            wyslij_wiadomosc(msgid, &msg);
            Wiadomosc odp;
            odbierz_wiadomosc(msgid, &odp, getpid()); // Czekaj na pracownika
        }

        // Awaria (10%)
        if (rand() % 100 < 10) {
            P(semid, 1); shm->kasy_samo[wybrana_kasa_samo].zablokowana = true; V(semid, 1);
            Wiadomosc msg = {MSG_BLOKADA_KASY, wybrana_kasa_samo, getpid(), "Awaria"};
            wyslij_wiadomosc(msgid, &msg);
            Wiadomosc odp;
            odbierz_wiadomosc(msgid, &odp, getpid());
        }

        // Koniec
        P(semid, 1);
        shm->kasy_samo[wybrana_kasa_samo].zajeta = false;
        shm->kasy_samo[wybrana_kasa_samo].obslugiwany_klient = 0;
        shm->klienci_samoobsluga++;
        shm->total_klienci_obsluzeni++;
        shm->total_produkty_sprzedane += ilosc;
        V(semid, 1);

        zapisz_raport_zakupow(id, getpid(), koszyk, ilosc, alkohol, "SAMOOBSLUGA", wybrana_kasa_samo+1, czas_start);
    }

    goto wyjscie_normalne;

    wyjscie_awaryjne:
    // Tutaj nie zapisujemy raportu

    wyjscie_normalne:
    P(semid, 1); shm->klienci_w_sklepie--; V(semid, 1);
    V(semid, 0); // Zwolnij miejsce w sklepie
    odlacz_pamiec(shm);
    return 0;
}