#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <pthread.h>
#include <errno.h>
#include <string.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"
#include "../include/visualization.h"

// Globalne ID do sprzatania
int semid, shmid, msgid;

// Mutex dla wątku (ochrona dostępu do pamięci dzielonej)
pthread_mutex_t monitor_mutex = PTHREAD_MUTEX_INITIALIZER;

// Flaga dla SIGINT (Ctrl+C)
volatile sig_atomic_t sigint_received = 0;

void cleanup() {
    printf("\n=== SPRZATANIE ===\n");
    usun_semafory(semid);
    usun_pamiec(shmid);
    usun_kolejke(msgid);
}

// Handler dla SIGINT (Ctrl+C)
void sigint_handler(int sig) {
    (void)sig;  // unused parameter
    
    // Ignoruj kolejne SIGINT
    if (sigint_received) {
        return;
    }
    
    printf("\n\n[MAIN] Otrzymano SIGINT (Ctrl+C)\n");
    printf("[MAIN] Zamykam sklep...\n");
    sigint_received = 1;
    
    // Wyrejestruj handler zeby kolejne Ctrl+C zabily proces
    signal(SIGINT, SIG_DFL);
}

// Handler dla SIGTERM (ignoruj w procesie głównym)
void sigterm_handler(int sig) {
    (void)sig;  // 
    // Proces główny ignoruje SIGTERM (wysyłamy go do dzieci)
}

// thred od kas - ile kas
void* monitor_kas(void* arg) {
    MonitorArgs* args = (MonitorArgs*)arg;
    int semid = args->semid;
    int shmid = args->shmid;
    bool* running = args->running;
    
    printf("[WĄTEK MONITOR] Uruchomiony (TID: %lu)\n", pthread_self());
    
    PamiecDzielona* shm = dolacz_pamiec(shmid);
    if (shm == NULL) {
        perror("dolacz_pamiec w wątku");
        pthread_exit(NULL);
    }
    
    int cykl = 0;
    
    while (*running) {
        cykl++;
        
       
        pthread_mutex_lock(&monitor_mutex);
        
        P(semid, 1);  // mutex pamięci dzielonej
        
        int klienci = shm->klienci_w_sklepie;
        int czynne_kasy = shm->czynne_kasy_samo;
        int kolejka_kasa1 = shm->kasy_stacjonarne[0].klienci_w_kolejce;
        bool kasa1_otwarta = shm->kasy_stacjonarne[0].otwarta;
        
        // Na każdych K klientów to jedna kasa
        int potrzebne_kasy = (klienci / KLIENTOW_NA_KASE) + 1;
        if (potrzebne_kasy < ZAWSZE_OTWARTE) {
            potrzebne_kasy = ZAWSZE_OTWARTE;  // minimum 3
        }
        if (potrzebne_kasy > KASY_SAMOOBSLUGA) {
            potrzebne_kasy = KASY_SAMOOBSLUGA;  // maksimum 6
        }
        
        // Otwórz/zamknij kasy samoobsługowe
        if (potrzebne_kasy != czynne_kasy) {
            if (potrzebne_kasy > czynne_kasy) {
                // Otwórz dodatkowe kasy
                for (int i = 0; i < KASY_SAMOOBSLUGA && czynne_kasy < potrzebne_kasy; i++) {
                    if (!shm->kasy_samo[i].czynna) {
                        shm->kasy_samo[i].czynna = true;
                        czynne_kasy++;
                        printf("[WĄTEK MONITOR] OTWARTO kasę samoobsługową #%d (klienci: %d)\n", 
                               i + 1, klienci);
                    }
                }
            } else {
                // Zamknij nadmiarowe kasy (tylko wolne)
                for (int i = KASY_SAMOOBSLUGA - 1; i >= ZAWSZE_OTWARTE && czynne_kasy > potrzebne_kasy; i--) {
                    if (shm->kasy_samo[i].czynna && !shm->kasy_samo[i].zajeta) {
                        shm->kasy_samo[i].czynna = false;
                        czynne_kasy--;
                        printf("[WĄTEK MONITOR] ZAMKNIĘTO kasę samoobsługową #%d (klienci: %d)\n", 
                               i + 1, klienci);
                    }
                }
            }
            shm->czynne_kasy_samo = czynne_kasy;
        }
        
        // Kasa stacjo Otwórz gdy >3 klientów w kolejce
        if (!kasa1_otwarta && kolejka_kasa1 > 3) {
            shm->kasy_stacjonarne[0].otwarta = true;
            printf("[WĄTEK MONITOR] 🏪 OTWARTO kasę stacjonarną #1 (kolejka: %d)\n", 
                   kolejka_kasa1);
        }
        
        V(semid, 1);
        pthread_mutex_unlock(&monitor_mutex);
        
        // RAPORT CO 10 CYKLI (10 sekund)
        if (cykl % 10 == 0) {
            //printf("[WĄTEK MONITOR] Raport: %d klientów, %d kas samo, kolejka kasa#1: %d\n",
                   //klienci, czynne_kasy, kolejka_kasa1);
        }
        
        sleep(1);  // sprawdzaj co sekundę
    }
    
    odlacz_pamiec(shm);
    printf("[WĄTEK MONITOR] Zakończony\n");
    pthread_exit(NULL);
}

int main(int argc, char* argv[]) {
    // sprawdz czy tryb wizualizacji
    bool tryb_wizualizacji = false;
    
    if (argc > 1 && (strcmp(argv[1], "--visual") == 0 || strcmp(argv[1], "-v") == 0)) {
        tryb_wizualizacji = true;
        printf("=== DYSKONT - TRYB WIZUALIZACJI ===\n");
        printf("Odswiezanie co 1 sekunde\n\n");
    } else {
        printf("=== DYSKONT - START ===\n");
    }
    
    // Rejestracja handlerów sygnałów
    signal(SIGINT, sigint_handler);
    signal(SIGTERM, sigterm_handler);  // ignoruj SIGTERM w głównym procesie
    if (!tryb_wizualizacji) {
        printf("[MAIN] Naciśnij Ctrl+C aby bezpiecznie zamknąć sklep\n\n");
    }
    
    //katalogi na raporty
    utworz_katalog_raportow();
    wyczysc_katalog_raportow();
    
    // Inicjalizacja IPC
    semid = utworz_semafory();
    if (semid == -1) {
        fprintf(stderr, "BŁĄD: Nie można utworzyć semaforów\n");
        return 1;
    }
    
    shmid = utworz_pamiec();
    if (shmid == -1) {
        fprintf(stderr, "BŁĄD: Nie można utworzyć pamięci dzielonej\n");
        usun_semafory(semid);
        return 1;
    }
    
    msgid = utworz_kolejke();
    if (msgid == -1) {
        fprintf(stderr, "BŁĄD: Nie można utworzyć kolejki komunikatów\n");
        usun_semafory(semid);
        usun_pamiec(shmid);
        return 1;
    }
    
    // Dolacz pamiec dzielona
    PamiecDzielona* shm = dolacz_pamiec(shmid);
    
    // Inicjalizacja stanu
    shm->klienci_w_sklepie = 0;
    shm->kolejka_samo = 0;
    shm->czynne_kasy_samo = ZAWSZE_OTWARTE;
    shm->ewakuacja = false;
    shm->sklep_zamkniety = false;
    
    // Statystyki
    shm->total_klienci_obsluzeni = 0;
    shm->total_produkty_sprzedane = 0;
    shm->total_weryfikacje_alkohol = 0;
    shm->total_blokady_kas = 0;
    shm->klienci_samoobsluga = 0;
    shm->klienci_stacjonarna = 0;
    
    // wizualizacja
    shm->ostatni_sygnal[0] = '\0';
    shm->czas_startu = time(NULL);
    
    // Kasy samoobslugowe
    for (int i = 0; i < KASY_SAMOOBSLUGA; i++) {
        shm->kasy_samo[i].id = i;
        shm->kasy_samo[i].czynna = (i < ZAWSZE_OTWARTE);
        shm->kasy_samo[i].zajeta = false;
        shm->kasy_samo[i].zablokowana = false;
        shm->kasy_samo[i].obslugiwany_klient = 0;
    }
    
    // Kasy stacjonarne
    for (int i = 0; i < KASY_STACJONARNE; i++) {
        shm->kasy_stacjonarne[i].id = i;
        shm->kasy_stacjonarne[i].otwarta = (i == 0);  // tylko #1 otwarta
        shm->kasy_stacjonarne[i].klienci_w_kolejce = 0;
    }
    
    if (!tryb_wizualizacji) {
        printf("\n=== STAN POCZATKOWY ===\n");
        printf("Kasy samoobslugowe czynne: %d/%d\n", shm->czynne_kasy_samo, KASY_SAMOOBSLUGA);
        printf("Kasa stacjonarna #1: OTWARTA\n");
        printf("Kasa stacjonarna #2: ZAMKNIETA (sygnal otwiera)\n");
    }
    
    // watek od kas - start
    if (!tryb_wizualizacji) {
        printf("\n=== URUCHAMIAM WĄTEK MONITORUJĄCY KASY ===\n");
    }
    pthread_t monitor_thread;
    bool monitor_running = true;
    
    MonitorArgs monitor_args;
    monitor_args.semid = semid;
    monitor_args.shmid = shmid;
    monitor_args.running = &monitor_running; //adres zmiennej bool
    
    int ret = pthread_create(&monitor_thread, NULL, monitor_kas, &monitor_args);
    if (ret != 0) {
        errno = ret;
        perror("pthread_create monitor");
        odlacz_pamiec(shm);
        cleanup();
        return 1;
    }
    if (!tryb_wizualizacji) {
        printf("[MAIN] Wątek monitorujący uruchomiony\n");
    }
    
    // start kierownik 
    if (!tryb_wizualizacji) {
        printf("\n=== URUCHAMIAM KIEROWNIKA ===\n");
    }
    pid_t kierownik_pid = fork();
    if (kierownik_pid == -1) {
        perror("fork kierownik");
        cleanup();
        return 1;
    }
    if (kierownik_pid == 0) {
        // PROCES DZIECKA - uruchom program kierownika
        
        // w trybie wizualizacji przekieruj stdout do /dev/null
        if (tryb_wizualizacji) {
            freopen("/dev/null", "w", stdout);
        }
        
        //bfor na indentyfikatory zasobow
        char semid_str[20], shmid_str[20], msgid_str[20];
        //Konweretowanie int na string
        sprintf(semid_str, "%d", semid);
        sprintf(shmid_str, "%d", shmid);
        sprintf(msgid_str, "%d", msgid);
        
        execl("./kierownik", "kierownik", semid_str, shmid_str, msgid_str, NULL);
        
        // Jeśli exec się nie powiódł (tylko wtedy dochodzimy tutaj)
        perror("execl kierownik");
        exit(1);
    }
    if (!tryb_wizualizacji) {
        printf("[MAIN] Kierownik PID: %d (uruchomiony przez exec)\n", kierownik_pid);
    }
    
    // === URUCHOM PRACOWNIKA ===
    if (!tryb_wizualizacji) {
        printf("\n=== URUCHAMIAM PRACOWNIKA ===\n");
    }
    pid_t pracownik_pid = fork();
    if (pracownik_pid == -1) {
        perror("fork pracownik");
        kill(kierownik_pid, SIGTERM);
        cleanup();
        return 1;
    }
    if (pracownik_pid == 0) {
        // PROCES DZIECKA - uruchom program pracownika
        
        // w trybie wizualizacji przekieruj stdout do /dev/null
        if (tryb_wizualizacji) {
            freopen("/dev/null", "w", stdout);
        }
        
        char semid_str[20], shmid_str[20], msgid_str[20];
        sprintf(semid_str, "%d", semid);
        sprintf(shmid_str, "%d", shmid);
        sprintf(msgid_str, "%d", msgid);
        
        execl("./pracownik", "pracownik", semid_str, shmid_str, msgid_str, NULL);
        
        // Jeśli exec się nie powiódł
        perror("execl pracownik");
        exit(1);
    }
    if (!tryb_wizualizacji) {
        printf("[MAIN] Pracownik PID: %d (uruchomiony przez exec)\n", pracownik_pid);
    }
    
    sleep(1);  // chwila na start
    
    // watek wizualizacji - uruchom teraz gdy mamy PID kierownika
    pthread_t viz_thread;
    bool viz_running = true;
    VizArgs viz_args;
    int utworzonych_klientow = 0;  // deklaracja tutaj zeby byla dostepna dla watku
    
    if (tryb_wizualizacji) {
        viz_args.semid = semid;
        viz_args.shmid = shmid;
        viz_args.running = &viz_running;
        viz_args.kierownik_pid = kierownik_pid;
        viz_args.utworzonych_klientow = &utworzonych_klientow;
        
        ret = pthread_create(&viz_thread, NULL, watek_wizualizacja, &viz_args);
        if (ret != 0) {
            errno = ret;
            perror("pthread_create wizualizacja");
            tryb_wizualizacji = false;
        }
    }
    
    // === URUCHOM KLIENTOW ===
   int LICZBA_KLIENTOW = 500; 
    if (!tryb_wizualizacji) {
        printf("\n=== TWORZE %d KLIENTOW ===\n", LICZBA_KLIENTOW);
    }

    for (int i = 1; i <= LICZBA_KLIENTOW; i++) {
        // 1. Sprawdź czy trwa ewakuacja (ustawiona przez Kierownika)
        if (shm->ewakuacja) {
            if (!tryb_wizualizacji) {
                printf("\n[MAIN] EWAKUACJA! Przerywam wpuszczanie klientów (utworzono %d)\n", i-1);
            }
            // Ważne: Zaktualizuj licznik, żeby main wiedział na ile procesów czekać
            utworzonych_klientow = i - 1; 
            LICZBA_KLIENTOW = utworzonych_klientow; 
            break; 
        }

        // 2. Sprawdź czy użytkownik nacisnął Ctrl+C 
        if (sigint_received) {
            if (!tryb_wizualizacji) {
                printf("\n[MAIN] Przerwano tworzenie klientów (utworzono %d/%d)\n", 
                       utworzonych_klientow, LICZBA_KLIENTOW);
            }
            break;
        }
        
        pid_t pid = fork();
        if (pid == -1) {
            perror("fork klient");
            if (!tryb_wizualizacji) {
                fprintf(stderr, "OSTRZEŻENIE: Nie udało się utworzyć klienta %d\n", i);
            }
            continue;  // próbuj dalej z innymi
        }
        if (pid == 0) {
            // PROCES DZIECKA - uruchom program klienta
            
            // w trybie wizualizacji przekieruj stdout do /dev/null
            if (tryb_wizualizacji) {
                freopen("/dev/null", "w", stdout);
            }
            
            char semid_str[20], shmid_str[20], msgid_str[20], nr_str[20];
            sprintf(semid_str, "%d", semid);
            sprintf(shmid_str, "%d", shmid);
            sprintf(msgid_str, "%d", msgid);
            sprintf(nr_str, "%d", i);
            
            execl("./klient", "klient", semid_str, shmid_str, msgid_str, nr_str, NULL);
            
            // Jeśli exec się nie powiódł
            perror("execl klient");
            exit(1);
        }
        if (!tryb_wizualizacji) {
            printf("[MAIN] Klient %d, PID: %d (uruchomiony przez exec)\n", i, pid);
        }
        utworzonych_klientow++;
        usleep(500000);  // 0.5s miedzy klientami
    }
    
    LICZBA_KLIENTOW = utworzonych_klientow;  // Zaktualizuj liczbę
    
    // Jeśli Ctrl+C - ustaw flagę zamknięcia i daj klientom czas na wyjście
    if (sigint_received) {
        if (!tryb_wizualizacji) {
            printf("\n[MAIN] Zamykam sklep - ustawiam flagę...\n");
        }
        
        // Ustaw flagę zamknięcia sklepu
        P(semid, 1);
        shm->sklep_zamkniety = true;
        shm->ewakuacja = true;  // Użyj mechanizmu ewakuacji
        V(semid, 1);
        
        // Obudź wszystkie procesy oczekujące na semafory
        for (int i = 0; i < 10; i++) {
            V(semid, 0);  // semafor sklepu
            V(semid, 2);  // semafor kas samoobsługowych
            V(semid, 3);  // semafor kasy stacjonarnej #1
            V(semid, 4);  // semafor kasy stacjonarnej #2
        }
        
        if (!tryb_wizualizacji) {
            printf("[MAIN] Czekam 3 sekundy na wyjście klientów...\n");
        }
        sleep(3);
        
        // Jeśli nadal są procesy - wymuś zakończenie
        if (!tryb_wizualizacji) {
            printf("[MAIN] Wymuszam zakończenie pozostałych procesów...\n");
        }
        kill(0, SIGTERM);
        sleep(1);
    }
    
    // Czekaj na wszystkich klientow
    if (!tryb_wizualizacji) {
        if (!sigint_received) {
            printf("\n[MAIN] Czekam na klientow...\n");
        } else {
            printf("\n[MAIN] Czekam na zakończenie procesów...\n");
        }
    }
    
    // Czekaj na wszystkie procesy z timeoutem
    int zebrano = 0;
    time_t start_wait = time(NULL);
    int timeout_sekund = sigint_received ? 5 : 30; // krótszy timeout po Ctrl+C
    
    while (zebrano < LICZBA_KLIENTOW) {
        pid_t pid = waitpid(-1, NULL, WNOHANG);
        if (pid > 0) {
            zebrano++;
        } else {
            // Sprawdz timeout
            if (difftime(time(NULL), start_wait) > timeout_sekund) {
                if (!tryb_wizualizacji) {
                    printf("[MAIN] TIMEOUT - zebrano %d/%d procesow\n", zebrano, LICZBA_KLIENTOW);
                }
                
                // Wymuś zabicie pozostałych procesów
                if (!tryb_wizualizacji) {
                    printf("[MAIN] Wymuszam zakończenie pozostałych procesów (SIGKILL)...\n");
                }
                kill(0, SIGKILL);
                sleep(1);
                
                // Zbierz wszystkie zombie
                while (waitpid(-1, NULL, WNOHANG) > 0) {
                    zebrano++;
                }
                break;
            }
            usleep(100000); // czekaj 0.1s
        }
    }
    
    // Dodatkowe czyszczenie zombie
    if (!tryb_wizualizacji) {
        printf("[MAIN] Czyszczenie zombie procesów...\n");
    }
    while (waitpid(-1, NULL, WNOHANG) > 0) {
        // zbieraj wszystkie pozostałe zombie
    }
    
    if (!tryb_wizualizacji) {
        printf("[MAIN] Zebrano procesy (%d)\n", zebrano);
    }
    
    // === ZAMYKANIE SKLEPU ===
    if (!tryb_wizualizacji) {
        if (sigint_received) {
            printf("\n[MAIN] Zamykam sklep (przerwano przez użytkownika)\n");
        } else {
            printf("\n[MAIN] Zamykam sklep (koniec dnia)\n");
        }
    }
    
    // Zatrzymaj wątek wizualizacji jesli jest
    if (tryb_wizualizacji) {
        viz_running = false;
        ret = pthread_join(viz_thread, NULL);
        if (ret != 0) {
            errno = ret;
            perror("pthread_join wizualizacja");
        }
    }
    
    // Zatrzymaj wątek monitorujący
    if (!tryb_wizualizacji) {
        printf("[MAIN] Zatrzymuję wątek monitorujący...\n");
    }
    monitor_running = false;
    
    ret = pthread_join(monitor_thread, NULL);
    if (ret != 0) {
        errno = ret;
        perror("pthread_join monitor");
    } else {
        if (!tryb_wizualizacji) {
            printf("[MAIN] Wątek monitorujący zakończony\n");
        }
    }
    
    // Ustaw flagę zamknięcia sklepu (jeśli nie była już ustawiona)
    if (!sigint_received) {
        P(semid, 1);
        shm->sklep_zamkniety = true;
        V(semid, 1);
    }
    
    // Jeśli NIE było Ctrl+C - normalne zamknięcie
    if (!sigint_received) {
        // Wybudz pracownika
        Wiadomosc wake;
        wake.typ = MSG_RAPORT;
        wake.klient_pid = 0;
        wyslij_wiadomosc(msgid, &wake);
        
        wait(NULL);  // czekaj na pracownika
        if (!tryb_wizualizacji) {
            printf("[MAIN] Pracownik zakonczyl\n");
        }
        
        // Zakoncz kierownika
        kill(kierownik_pid, SIGTERM);
        wait(NULL);
        if (!tryb_wizualizacji) {
            printf("[MAIN] Kierownik zakonczyl\n");
        }
    } else {
        // Po Ctrl+C - już wysłaliśmy SIGTERM wcześniej, tylko zbierz procesy
        if (!tryb_wizualizacji) {
            printf("[MAIN] Zbieranie pozostałych procesów (pracownik, kierownik)...\n");
        }
        
        // Zbierz wszystkie pozostałe procesy dziecka
        while (wait(NULL) > 0) {
            // kontynuuj zbieranie
        }
        
        if (!tryb_wizualizacji) {
            printf("[MAIN] Wszystkie procesy zakończone\n");
        }
    }
    
    // === RAPORT KONCOWY ===
    printf("\n========== RAPORT KONCOWY ==========\n");
    printf("Obsluzonych klientow:    %d\n", shm->total_klienci_obsluzeni);
    printf("Sprzedanych produktow:   %d\n", shm->total_produkty_sprzedane);
    printf("Srednia produktow/klient: %.2f\n", 
           shm->total_klienci_obsluzeni > 0 ? 
           (float)shm->total_produkty_sprzedane / shm->total_klienci_obsluzeni : 0);
    printf("Weryfikacje alkoholu:    %d\n", shm->total_weryfikacje_alkohol);
    printf("Blokady kas:             %d\n", shm->total_blokady_kas);
    printf("Klienci samoobsluga:     %d\n", shm->klienci_samoobsluga);
    printf("Klienci stacjonarna:     %d\n", shm->klienci_stacjonarna);
    printf("----------------------------------------\n");
    
    // Informacje o kasach samoobsługowych
    printf("KASY SAMOOBSLUGOWE:\n");
    printf("  Czynnych na koniec:    %d/%d\n", shm->czynne_kasy_samo, KASY_SAMOOBSLUGA);
    int otwarte_samo = 0;
    for (int i = 0; i < KASY_SAMOOBSLUGA; i++) {
        if (shm->kasy_samo[i].czynna) {
            otwarte_samo++;
            printf("  Kasa #%d: CZYNNA%s\n", i + 1, 
                   shm->kasy_samo[i].zajeta ? " (zajeta)" : "");
        }
    }
    
    // Informacje o kasach stacjonarnych
    printf("KASY STACJONARNE:\n");
    printf("  Kasa #1: %s", shm->kasy_stacjonarne[0].otwarta ? "OTWARTA" : "ZAMKNIETA");
    if (shm->kasy_stacjonarne[0].klienci_w_kolejce > 0) {
        printf(" (kolejka: %d)", shm->kasy_stacjonarne[0].klienci_w_kolejce);
    }
    printf("\n");
    
    printf("  Kasa #2: %s", shm->kasy_stacjonarne[1].otwarta ? "OTWARTA" : "ZAMKNIETA");
    if (shm->kasy_stacjonarne[1].klienci_w_kolejce > 0) {
        printf(" (kolejka: %d)", shm->kasy_stacjonarne[1].klienci_w_kolejce);
    }
    printf("\n");
    
    printf("====================================\n");
    
    // Raporty - tylko w trybie normalnym i bez przerwania
    if (!tryb_wizualizacji && !sigint_received) {
        printf("\n=== RAPORTY ZAKUPÓW ===\n");
        printf("Podaj numer klienta aby wyświetlić raport (0 = pomiń): ");
        fflush(stdout);
        
        int nr_klienta = 0;
        if (scanf("%d", &nr_klienta) != 1) {
            fprintf(stderr, "BŁĄD: Nieprawidłowy numer\n");
            nr_klienta = 0;
        }
        
        if (nr_klienta > 0) {
            wyswietl_raport_klienta(nr_klienta);
        } else {
            printf("Pominięto wyświetlanie raportu.\n");
        }
    }
    
    printf("\nNaciśnij Enter aby zakończyć...\n");
    // Wyczyść bufor
    while (getchar() != '\n');
    getchar();
    
    // Sprzatanie
    odlacz_pamiec(shm);
    cleanup();
    
    return 0;
}