#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"


    int znajdz_wolna_kase(int semid, PamiecDzielona *shm) {
    P(semid, 1); // Mutex dla pamięci

    for(int i = 0; i < KASY_SAMOOBSLUGA; i++) {
        // Sprawdzamy: CZYNNNA, NIEZAJĘTA i NIEZABLOKOWANA
        if (shm->kasy_samo[i].czynna && !shm->kasy_samo[i].zajeta && !shm->kasy_samo[i].zablokowana) {
            shm->kasy_samo[i].zajeta = true;
            shm->kasy_samo[i].obslugiwany_klient = getpid();
            V(semid, 1); 
            return i; // ZWRACAMY INDEKS (0 do 5)
        }
    }
    V(semid, 1);
    return -1; 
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

    //Zakupy (symulacja)
    int czas_zakupow = 2 + rand() % 4;  // 2-5 sekund
    printf("[KLIENT %d] Robię zakupy przez %d sekund...\n", nr_klienta, czas_zakupow);
    sleep(czas_zakupow);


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

    
    // 95% samo, 5% stacjo
    
    int losuj_kase = rand() % 100;  // 0-99
    bool ide_do_stacjonarnej = (losuj_kase < 5);  // 0-4 = 5%
    
    if (ide_do_stacjonarnej) {
        // KASA STACJONARNA #1
        printf("[KLIENT %d] Idę do kasy STACJONARNEJ #1...\n", nr_klienta);
        
        // Sprawdź czy kasa jest otwarta
        P(semid, 1);  // Mutex
        bool kasa_otwarta = shm->kasy_stacjonarne[0].otwarta;
        V(semid, 1);
        
        if (!kasa_otwarta) {
            printf("[KLIENT %d] Kasa stacjonarna zamknięta - idę do samoobsługi\n", nr_klienta);
            ide_do_stacjonarnej = false;
        } else {
            // Czekaj na kasjera
            P(semid, 3);  // Semafor[3] = kasa stacjonarna #1
            
            printf("[KLIENT %d] Jestem przy kasie stacjonarnej #1\n", nr_klienta);
            
            // Weryfikacja alkoholu przez kasjera (nie pracownika!)
            if (ma_alkohol) {
                printf("[KLIENT %d] Mam alkohol - kasjer weryfikuje...\n", nr_klienta);
                sleep(2);
                printf("[KLIENT %d] Kasjer zweryfikował wiek\n", nr_klienta);
            }
            
            // Kasowanie przez kasjera
            printf("[KLIENT %d] Kasjer kasuje produkty...\n", nr_klienta);
            sleep(liczba_produktow * 1);
            
            printf("[KLIENT %d] Zapłacono przy kasie stacjonarnej!\n", nr_klienta);

            // Statystyki
            P(semid, 1);
            shm->total_klienci_obsluzeni++;
            shm->total_produkty_sprzedane += liczba_produktow;
            shm->klienci_stacjonarna++;
            if (ma_alkohol) shm->total_weryfikacje_alkohol++;
            V(semid, 1);
            
            // Zwolnij kasę
            V(semid, 3);
            
            // Pomiń całą samoobsługę - idź do wyjścia
            goto wyjscie_ze_sklepu;
        }
    }
    
    
    // KASA SAMOOBSŁUGOWA 
    
    if (!ide_do_stacjonarnej) {
        printf("[KLIENT %d] Idę do kasy samoobsługowej...\n", nr_klienta);
        
        int moja_kasa = -1;
    
    while (moja_kasa == -1) {
        P(semid, 2);  // Czekaj na sygnał wolnej kasy
        
        moja_kasa = znajdz_wolna_kase(semid, shm);
        
        if (moja_kasa == -1) {
    
            V(semid, 2);
            usleep(100000); // 0.1s przerwy
        }
    }
    
    // Logika kasowania
    printf("[KLIENT %d] Zajmuję kasę #%d (indeks %d)\n", nr_klienta, moja_kasa + 1, moja_kasa);
    sleep(liczba_produktow); 

    if (ma_alkohol) {

        if (shm->ewakuacja) {
            printf("[KLIENT %d] EWAKUACJA - pomijam weryfikację!\n", nr_klienta);
        } else {
            printf("[KLIENT %d] Mam alkohol - wzywam pracownika...\n", nr_klienta);
       
        
        // Wyślij wiadomość do pracownika
        Wiadomosc msg;
        msg.typ = MSG_WERYFIKACJA_WIEKU;
        msg.kasa_id = moja_kasa;
        msg.klient_pid = moj_pid;
        sprintf(msg.info, "Klient nr %d, kasa %d", nr_klienta, moja_kasa);
        
        wyslij_wiadomosc(msgid, &msg);
        printf("[KLIENT %d] Wysłałem prośbę o weryfikację\n", nr_klienta);
        
        // Czekaj na odpowiedź (typ = mój PID!)
        Wiadomosc odpowiedz;
        printf("[KLIENT %d] Czekam na pracownika...\n", nr_klienta);
        odbierz_wiadomosc(msgid, &odpowiedz, moj_pid);
        
        printf("[KLIENT %d] Pracownik zweryfikował wiek!\n", nr_klienta);

        // Statystyka weryfikacji
        P(semid, 1);
        shm->total_weryfikacje_alkohol++;
        V(semid, 1);
    }

}
    // 20% szans na blokadę 
        if (rand() % 100 < 20) {
            printf("[KLIENT %d] KASA SIĘ ZABLOKOWAŁA!\n", nr_klienta);
        
            // Sprawdź ewakuację
        if (shm->ewakuacja) {
            printf("[KLIENT %d] EWAKUACJA - pomijam odblokowanie!\n", nr_klienta);
        } else {
            //Oznacz kasę jako zablokowaną
            P(semid, 1);  // MUTEX
            shm->kasy_samo[moja_kasa].zablokowana = true;
            V(semid, 1);  // MUTEX

            //wiadomość do pracownika
            Wiadomosc msg;
            msg.typ = MSG_BLOKADA_KASY;
            msg.kasa_id = moja_kasa;
            msg.klient_pid = moj_pid;
            sprintf(msg.info, "Kasa #%d zablokowana", moja_kasa);
            
            wyslij_wiadomosc(msgid, &msg);
            printf("[KLIENT %d] Wzywam pracownika...\n", nr_klienta);
            
            // Czekaj na odblokowanie (typ = mój PID)
            Wiadomosc odpowiedz;
            printf("[KLIENT %d] Czekam na odblokowanie...\n", nr_klienta);
            odbierz_wiadomosc(msgid, &odpowiedz, moj_pid);
            
            printf("[KLIENT %d] Kasa odblokowana! Kontynuuję\n", nr_klienta);
            // Statystyka blokad
            P(semid, 1);
            shm->total_blokady_kas++;
            V(semid, 1);
        }
        }
    
    printf("[KLIENT %d] Zapłacono!\n", nr_klienta);
    // Statystyki
    P(semid, 1);
    shm->total_klienci_obsluzeni++;
    shm->total_produkty_sprzedane += liczba_produktow;
    shm->klienci_samoobsluga++;
    
    // ZWALNIANIEmake
    shm->kasy_samo[moja_kasa].zajeta = false;
    shm->kasy_samo[moja_kasa].obslugiwany_klient = 0;
    V(semid, 1);  
    
    printf("[KLIENT %d] Zwolniłem kasę #%d\n", nr_klienta, moja_kasa + 1);
    V(semid, 2);
    } // Oddaj zasób do semafora kas
    wyjscie_ze_sklepu:
    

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
