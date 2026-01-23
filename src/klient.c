#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <pthread.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

// Globalna flaga ewakuacji dla watku
volatile bool ewakuacja_aktywna = false;
PamiecDzielona* global_shm = NULL;

// Watek monitorujacy ewakuacje
void* monitor_ewakuacji(void* arg) {
    while (!ewakuacja_aktywna) {
        if (global_shm && global_shm->ewakuacja) {
            ewakuacja_aktywna = true;
            break;
        }
        usleep(100000); // sprawdzaj co 0.1s
    }
    return NULL;
}

// Wybiera lepsza kase stacjonarna
// Zwraca: 0 = kasa #1, 1 = kasa #2, -1 = obie zamkniete
int wybierz_kase_stacjonarna(int semid, PamiecDzielona *shm) {
    P(semid, 1);
    
    bool kasa1_otwarta = shm->kasy_stacjonarne[0].otwarta;
    bool kasa2_otwarta = shm->kasy_stacjonarne[1].otwarta;
    int kolejka1 = shm->kasy_stacjonarne[0].klienci_w_kolejce;
    int kolejka2 = shm->kasy_stacjonarne[1].klienci_w_kolejce;
    
    V(semid, 1);
    
    // obie zamkniete
    if (!kasa1_otwarta && !kasa2_otwarta) {
        return -1;
    }
    
    // tylko jedna otwarta
    if (kasa1_otwarta && !kasa2_otwarta) return 0;
    if (!kasa1_otwarta && kasa2_otwarta) return 1;
    
    // obie otwarte - krotsza kolejka
    if (kolejka1 <= kolejka2) {
        return 0;
    } else {
        return 1;
    }
}

// Szuka wolnej kasy samoobslugowej
// Zwraca indeks (0-5) lub -1 jesli brak
int znajdz_wolna_kase(int semid, PamiecDzielona *shm) {
    P(semid, 1);

    for (int i = 0; i < KASY_SAMOOBSLUGA; i++) {
        if (shm->kasy_samo[i].czynna && 
            !shm->kasy_samo[i].zajeta && 
            !shm->kasy_samo[i].zablokowana) {
            
            shm->kasy_samo[i].zajeta = true;
            shm->kasy_samo[i].obslugiwany_klient = getpid();
            V(semid, 1);
            return i;
        }
    }
    
    V(semid, 1);
    return -1;
}


void proces_klient(int semid, int shmid, int msgid, int nr_klienta) {
    pid_t moj_pid = getpid();
    
    // Losowanie - kazdy klient ma inne ziarno
    srand(time(NULL) ^ (moj_pid << 16));
    
    // Zapamiętaj czas rozpoczęcia (do raportu)
    time_t czas_start = time(NULL);
    
    printf("[KLIENT %d PID:%d] START\n", nr_klienta, moj_pid);
    
    // === WEJSCIE DO SKLEPU ===
    printf("[KLIENT %d] Probuje wejsc do sklepu...\n", nr_klienta);
    
    P(semid, 0);  // czekaj na miejsce w sklepie
    
    PamiecDzielona* shm = dolacz_pamiec(shmid);
    global_shm = shm; // ustaw globalny wskaznik
    
    // Sprawdz czy ewakuacja
    if (ewakuacja_aktywna) {
        printf("[KLIENT %d] EWAKUACJA - nie wchodze!\n", nr_klienta);
        V(semid, 0);
        odlacz_pamiec(shm);
        return;
    }
    
    // Uruchom watek monitorujacy ewakuacje
    pthread_t ewakuacja_thread;
    pthread_create(&ewakuacja_thread, NULL, monitor_ewakuacji, NULL);
    
    P(semid, 1);
    shm->klienci_w_sklepie++;
    int ile_klientow = shm->klienci_w_sklepie;
    V(semid, 1);
    
    printf("[KLIENT %d] WSZEDLEM! (W sklepie: %d klientow)\n", nr_klienta, ile_klientow);

    // === ZAKUPY ===
    int czas_zakupow = 2 + rand() % 4;  // 2-5 sekund
    printf("[KLIENT %d] Robie zakupy przez %d sekund...\n", nr_klienta, czas_zakupow);
    
    // Zakupy z mozliwoscia przerwania
    for (int i = 0; i < czas_zakupow; i++) {
        if (ewakuacja_aktywna) {
            printf("[KLIENT %d] EWAKUACJA podczas zakupow!\n", nr_klienta);
            goto wyjscie_ze_sklepu;
        }
        sleep(1);
    }

    // Lista zakupow
    int liczba_produktow = MIN_PRODUKTOW + rand() % (MAX_PRODUKTOW - MIN_PRODUKTOW + 1);
    printf("[KLIENT %d] Mam %d produktow.\n", nr_klienta, liczba_produktow);

    Kategoria koszyk[10];
    bool ma_alkohol = false;
    const char* nazwy[] = {"OWOCE", "WARZYWA", "PIECZYWO", "NABIAL", "ALKOHOL", "WEDLINY"};

    for (int i = 0; i < liczba_produktow; i++) {
        koszyk[i] = rand() % 6;
        if (koszyk[i] == ALKOHOL) {
            ma_alkohol = true;
        }
        printf("  [%d] %s\n", i + 1, nazwy[koszyk[i]]);
    }
    
    if (ma_alkohol) {
        printf("[KLIENT %d] Mam alkohol - potrzebna weryfikacja!\n", nr_klienta);
    }
    
    // Zmienne do raportu
    char typ_kasy[32] = "";
    int nr_kasy_raport = 0;
    
    // === WYBOR KASY (po zakupach, zeby widziec aktualny stan) ===
    // 95% samoobsluga, 5% stacjonarna
    int los = rand() % 100;
    bool probuj_stacjonarna = (los < 5);  // pierwsza preferencja
    bool byl_timeout_samo = false;  // flaga aby uniknąć nieskończonej pętli
    
    printf("[KLIENT %d] Wylosowalem %d -> %s\n", nr_klienta, los,
           probuj_stacjonarna ? "KASA STACJONARNA" : "SAMOOBSLUGA");

    // === KASA STACJONARNA ===
    if (probuj_stacjonarna) {
        // Sprawdz ewakuacje przed idzeniem do kasy
        if (ewakuacja_aktywna) {
            printf("[KLIENT %d] EWAKUACJA - opuszczam sklep!\n", nr_klienta);
            goto wyjscie_ze_sklepu;
        }
        
        int wybrana_kasa = wybierz_kase_stacjonarna(semid, shm);
        
        if (wybrana_kasa == -1) {
            printf("[KLIENT %d] Obie kasy stacjonarne zamkniete - ide do samoobslugi\n", nr_klienta);
            probuj_stacjonarna = false;  // przejdź do samoobsługi
            // NIE używamy goto - kod poniżej obsłuży samoobsługę
        } else {
            int nr_kasy = wybrana_kasa + 1;
            int semafor_kasy = 3 + wybrana_kasa;  // semafor [3] lub [4]
            
            printf("[KLIENT %d] Ide do kasy STACJONARNEJ #%d\n", nr_klienta, nr_kasy);
            
            // Dodaj sie do kolejki
            P(semid, 1);
            shm->kasy_stacjonarne[wybrana_kasa].klienci_w_kolejce++;
            V(semid, 1);
            
            // Czekaj na swoja kolej
            P(semid, semafor_kasy);
            
            // Sprawdz ewakuacje po wyjsciu z kolejki
            if (ewakuacja_aktywna) {
                printf("[KLIENT %d] EWAKUACJA - opuszczam sklep!\n", nr_klienta);
                P(semid, 1);
                shm->kasy_stacjonarne[wybrana_kasa].klienci_w_kolejce--;
                V(semid, 1);
                V(semid, semafor_kasy);
                goto wyjscie_ze_sklepu;
            }
            
            // Moja kolej - usun z kolejki
            P(semid, 1);
            shm->kasy_stacjonarne[wybrana_kasa].klienci_w_kolejce--;
            V(semid, 1);
            
            printf("[KLIENT %d] Jestem przy kasie stacjonarnej #%d\n", nr_klienta, nr_kasy);
            
            // typ kasy do raportu
            snprintf(typ_kasy, sizeof(typ_kasy), "Stacjonarna");
            nr_kasy_raport = nr_kasy;
            
            // Weryfikacja alkoholu
            if (ma_alkohol) {
                printf("[KLIENT %d] Kasjer weryfikuje wiek...\n", nr_klienta);
                sleep(1);
                
                // Sprawdz ewakuacje podczas weryfikacji
                if (ewakuacja_aktywna) {
                    printf("[KLIENT %d] EWAKUACJA podczas weryfikacji!\n", nr_klienta);
                    V(semid, semafor_kasy);
                    goto wyjscie_ze_sklepu;
                }
                
                sleep(1);
                printf("[KLIENT %d] Wiek zweryfikowany!\n", nr_klienta);
                
                P(semid, 1);
                shm->total_weryfikacje_alkohol++;
                V(semid, 1);
            }
            
            // Kasowanie - sprawdzaj ewakuacje co sekunde
            printf("[KLIENT %d] Kasjer kasuje produkty...\n", nr_klienta);
            for (int i = 0; i < liczba_produktow; i++) {
                if (ewakuacja_aktywna) {
                    printf("[KLIENT %d] EWAKUACJA podczas kasowania!\n", nr_klienta);
                    V(semid, semafor_kasy);
                    goto wyjscie_ze_sklepu;
                }
                sleep(1);
            }
            
            printf("[KLIENT %d] Zaplacono przy kasie #%d!\n", nr_klienta, nr_kasy);
            
            // Statystyki
            P(semid, 1);
            shm->total_klienci_obsluzeni++;
            shm->total_produkty_sprzedane += liczba_produktow;
            shm->klienci_stacjonarna++;
            V(semid, 1);
            
            // Zwolnij kase
            V(semid, semafor_kasy);
            
            goto wyjscie_ze_sklepu;
        }
    }

    // === KASA SAMOOBSLUGOWA ===
    if (!probuj_stacjonarna) {
        printf("[KLIENT %d] Ide do kasy samoobslugowej...\n", nr_klienta);
        
        int moja_kasa = -1;
        
        // Dodaj się do kolejki oczekujących
        P(semid, 1);
        shm->kolejka_samo++;
        V(semid, 1);
        
        // Szukaj wolnej kasy z timeoutem (tylko jeśli nie było już timeout)
        time_t start_czekania = time(NULL);
        bool czy_timeout = false;
        
        while (moja_kasa == -1) {
            // Sprawdz ewakuacje
            if (ewakuacja_aktywna) {
                printf("[KLIENT %d] EWAKUACJA podczas szukania kasy!\n", nr_klienta);
                // Usun się z kolejki
                P(semid, 1);
                shm->kolejka_samo--;
                V(semid, 1);
                goto wyjscie_ze_sklepu;
            }
            
            // Sprawdź timeout - przekieruj do kasy stacjonarnej (tylko raz!)
            if (!byl_timeout_samo && difftime(time(NULL), start_czekania) > MAX_CZAS_OCZEKIWANIA) {
                printf("[KLIENT %d] TIMEOUT w kolejce samo (%d sek) - probuje kase STACJONARNA!\n", 
                       nr_klienta, MAX_CZAS_OCZEKIWANIA);
                
                // Usun się z kolejki samoobsługowej
                P(semid, 1);
                shm->kolejka_samo--;
                V(semid, 1);
                
                byl_timeout_samo = true;
                czy_timeout = true;
                break;
            }
            
            P(semid, 2);  // czekaj na wolna kase
            moja_kasa = znajdz_wolna_kase(semid, shm);
            
            if (moja_kasa == -1) {
                V(semid, 2);
                usleep(100000);
            }
        }
        
        // Jeśli był timeout - spróbuj kasę stacjonarną
        if (czy_timeout) {
            int wybrana_kasa = wybierz_kase_stacjonarna(semid, shm);
            
            if (wybrana_kasa == -1) {
                printf("[KLIENT %d] Kasy stacjonarne zamkniete - wracam do kolejki samo (bez timeoutu)\n", 
                       nr_klienta);
                
                // Wróć do kolejki samo, ale już bez timeoutu (nie będzie więcej przekierowań)
                P(semid, 1);
                shm->kolejka_samo++;
                V(semid, 1);
                
                // Czekaj bez timeoutu
                while (moja_kasa == -1) {
                    if (ewakuacja_aktywna) {
                        P(semid, 1);
                        shm->kolejka_samo--;
                        V(semid, 1);
                        goto wyjscie_ze_sklepu;
                    }
                    
                    P(semid, 2);
                    moja_kasa = znajdz_wolna_kase(semid, shm);
                    
                    if (moja_kasa == -1) {
                        V(semid, 2);
                        usleep(100000);
                    }
                }
                
                // Mamy kasę samo
                P(semid, 1);
                shm->kolejka_samo--;
                V(semid, 1);
                
            } else {
                // Obsługa kasy stacjonarnej (kod już istnieje poniżej)
                int nr_kasy = wybrana_kasa + 1;
                int semafor_kasy = 3 + wybrana_kasa;
                
                printf("[KLIENT %d] Przekierowano do kasy STACJONARNEJ #%d (po timeout samo)\n", 
                       nr_klienta, nr_kasy);
                
                // Dodaj do kolejki stacjonarnej
                P(semid, 1);
                shm->kasy_stacjonarne[wybrana_kasa].klienci_w_kolejce++;
                V(semid, 1);
                
                P(semid, semafor_kasy);
                
                if (ewakuacja_aktywna) {
                    P(semid, 1);
                    shm->kasy_stacjonarne[wybrana_kasa].klienci_w_kolejce--;
                    V(semid, 1);
                    V(semid, semafor_kasy);
                    goto wyjscie_ze_sklepu;
                }
                
                P(semid, 1);
                shm->kasy_stacjonarne[wybrana_kasa].klienci_w_kolejce--;
                V(semid, 1);
                
                snprintf(typ_kasy, sizeof(typ_kasy), "Stacjonarna");
                nr_kasy_raport = nr_kasy;
                
                if (ma_alkohol) {
                    sleep(2);
                    P(semid, 1);
                    shm->total_weryfikacje_alkohol++;
                    V(semid, 1);
                }
                
                for (int i = 0; i < liczba_produktow; i++) {
                    if (ewakuacja_aktywna) {
                        V(semid, semafor_kasy);
                        goto wyjscie_ze_sklepu;
                    }
                    sleep(1);
                }
                
                P(semid, 1);
                shm->total_klienci_obsluzeni++;
                shm->total_produkty_sprzedane += liczba_produktow;
                shm->klienci_stacjonarna++;
                V(semid, 1);
                
                V(semid, semafor_kasy);
                goto wyjscie_ze_sklepu;
            }
        } else {
            // Mamy kasę samo - brak timeout
            P(semid, 1);
            shm->kolejka_samo--;
            V(semid, 1);
        }
        
        printf("[KLIENT %d] Zajmuje kase #%d\n", nr_klienta, moja_kasa + 1);
        
        // typ kasy do raportu
        snprintf(typ_kasy, sizeof(typ_kasy), "Samoobsługowa");
        nr_kasy_raport = moja_kasa + 1;
        
        // Kasowanie produktow - sprawdzaj ewakuacje co sekunde
        for (int i = 0; i < liczba_produktow; i++) {
            if (ewakuacja_aktywna) {
                printf("[KLIENT %d] EWAKUACJA podczas kasowania!\n", nr_klienta);
                // Zwolnij kase
                P(semid, 1);
                shm->kasy_samo[moja_kasa].zajeta = false;
                shm->kasy_samo[moja_kasa].obslugiwany_klient = 0;
                V(semid, 1);
                V(semid, 2);
                goto wyjscie_ze_sklepu;
            }
            sleep(1);
        }
        
        // Sprawdz ewakuacje przed weryfikacja
        if (ewakuacja_aktywna) {
            printf("[KLIENT %d] EWAKUACJA - opuszczam kase!\n", nr_klienta);
            P(semid, 1);
            shm->kasy_samo[moja_kasa].zajeta = false;
            shm->kasy_samo[moja_kasa].obslugiwany_klient = 0;
            V(semid, 1);
            V(semid, 2);
            goto wyjscie_ze_sklepu;
        }
        
        // Weryfikacja alkoholu - potrzebny pracownik
        if (ma_alkohol) {
            printf("[KLIENT %d] Mam alkohol - wzywam pracownika...\n", nr_klienta);
            
            Wiadomosc msg;
            msg.typ = MSG_WERYFIKACJA_WIEKU;
            msg.kasa_id = moja_kasa;
            msg.klient_pid = moj_pid;
            sprintf(msg.info, "Klient %d, kasa %d", nr_klienta, moja_kasa);
            
            wyslij_wiadomosc(msgid, &msg);
            
            // Czekaj na odpowiedz
            Wiadomosc odpowiedz;
            printf("[KLIENT %d] Czekam na pracownika...\n", nr_klienta);
            odbierz_wiadomosc(msgid, &odpowiedz, moj_pid);
            
            // Sprawdz ewakuacje po weryfikacji
            if (ewakuacja_aktywna) {
                printf("[KLIENT %d] EWAKUACJA po weryfikacji!\n", nr_klienta);
                P(semid, 1);
                shm->kasy_samo[moja_kasa].zajeta = false;
                shm->kasy_samo[moja_kasa].obslugiwany_klient = 0;
                V(semid, 1);
                V(semid, 2);
                goto wyjscie_ze_sklepu;
            }
            
            printf("[KLIENT %d] Pracownik zweryfikowal wiek!\n", nr_klienta);
            
            P(semid, 1);
            shm->total_weryfikacje_alkohol++;
            V(semid, 1);
        }
        
        // Sprawdz ewakuacje przed blokada
        if (ewakuacja_aktywna) {
            printf("[KLIENT %d] EWAKUACJA - opuszczam kase!\n", nr_klienta);
            P(semid, 1);
            shm->kasy_samo[moja_kasa].zajeta = false;
            shm->kasy_samo[moja_kasa].obslugiwany_klient = 0;
            V(semid, 1);
            V(semid, 2);
            goto wyjscie_ze_sklepu;
        }
        
        // Losowa blokada kasy (20% szans)
        if (rand() % 100 < 20) {
            printf("[KLIENT %d] KASA SIE ZABLOKOWALA!\n", nr_klienta);
            
            P(semid, 1);
            shm->kasy_samo[moja_kasa].zablokowana = true;
            V(semid, 1);
            
            Wiadomosc msg;
            msg.typ = MSG_BLOKADA_KASY;
            msg.kasa_id = moja_kasa;
            msg.klient_pid = moj_pid;
            sprintf(msg.info, "Kasa #%d zablokowana", moja_kasa);
            
            wyslij_wiadomosc(msgid, &msg);
            printf("[KLIENT %d] Wzywam pracownika...\n", nr_klienta);
            
            Wiadomosc odpowiedz;
            odbierz_wiadomosc(msgid, &odpowiedz, moj_pid);
            
            // Sprawdz ewakuacje po odblokowaniu
            if (ewakuacja_aktywna) {
                printf("[KLIENT %d] EWAKUACJA po odblokowaniu!\n", nr_klienta);
                P(semid, 1);
                shm->kasy_samo[moja_kasa].zajeta = false;
                shm->kasy_samo[moja_kasa].obslugiwany_klient = 0;
                V(semid, 1);
                V(semid, 2);
                goto wyjscie_ze_sklepu;
            }
            
            printf("[KLIENT %d] Kasa odblokowana!\n", nr_klienta);
            
            P(semid, 1);
            shm->total_blokady_kas++;
            V(semid, 1);
        }
        
        // Ostatnie sprawdzenie przed platnoscia
        if (ewakuacja_aktywna) {
            printf("[KLIENT %d] EWAKUACJA przed platnoscia!\n", nr_klienta);
            P(semid, 1);
            shm->kasy_samo[moja_kasa].zajeta = false;
            shm->kasy_samo[moja_kasa].obslugiwany_klient = 0;
            V(semid, 1);
            V(semid, 2);
            goto wyjscie_ze_sklepu;
        }
        
        printf("[KLIENT %d] Zaplacono!\n", nr_klienta);
        
        // Statystyki i zwolnienie kasy
        P(semid, 1);
        shm->total_klienci_obsluzeni++;
        shm->total_produkty_sprzedane += liczba_produktow;
        shm->klienci_samoobsluga++;
        shm->kasy_samo[moja_kasa].zajeta = false;
        shm->kasy_samo[moja_kasa].obslugiwany_klient = 0;
        V(semid, 1);
        
        printf("[KLIENT %d] Zwolnilem kase #%d\n", nr_klienta, moja_kasa + 1);
        V(semid, 2);
    }

wyjscie_ze_sklepu:
    // generowanie zakupow
    if (typ_kasy[0] != '\0') {  // Jeśli był przy kasie (nie ewakuacja)
        printf("[KLIENT %d] Generuję raport zakupów...\n", nr_klienta);
        zapisz_raport_zakupow(nr_klienta, moj_pid, koszyk, liczba_produktow,
                              ma_alkohol, typ_kasy, nr_kasy_raport, czas_start);
    }
    
    //wyjscie ze sklepu
    printf("[KLIENT %d] Wychodze ze sklepu\n", nr_klienta);
    
    P(semid, 1);
    shm->klienci_w_sklepie--;
    int ile_zostalo = shm->klienci_w_sklepie;
    V(semid, 1);
    
    V(semid, 0);  // zwolnij miejsce
    
    printf("[KLIENT %d] WYSZEDEM (Zostalo: %d klientow)\n", nr_klienta, ile_zostalo);
    
    odlacz_pamiec(shm);
    printf("[KLIENT %d] KONIEC\n", nr_klienta);
}
