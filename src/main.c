#define _DEFAULT_SOURCE  // To naprawia usleep i implicit declaration
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#include <pthread.h>
#include <string.h>
#include <stdbool.h>

// Dodane biblioteki systemowe do obsługi IPC w funkcji sprzątania
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/msg.h>

#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"
#include "../include/visualization.h"

// --- Zmienne Globalne ---
volatile sig_atomic_t keep_running = 1;
int semid, shmid, msgid;
PamiecDzielona* shm;

// PID-y procesów
pid_t pid_kierownik = 0;
pid_t pid_pracownik = 0;

// Mutex dla wątku monitorującego 
pthread_mutex_t monitor_mutex = PTHREAD_MUTEX_INITIALIZER;

// --- Handler Sygnału 
void signal_handler(int sig) {
    // Wypisz info 
    if (sig == SIGINT) {
        write(STDOUT_FILENO, "\n[MAIN] Otrzymano SIGINT\n", 25);
    } else if (sig == SIGTERM) {
        write(STDOUT_FILENO, "\n[MAIN] Otrzymano SIGTERM\n", 26);
    }
    keep_running = 0;
}

// --- Wątek Monitorujący (Reguła K) ---
void* monitor_kas(void* arg) {
    (void)arg;
    
    while (keep_running) {
        pthread_mutex_lock(&monitor_mutex);
        
        // sprawdzenie czy SHM istnieje
        if (!shm) {
             pthread_mutex_unlock(&monitor_mutex);
             break;
        }

        P(semid, 1); // Blokada sekcji krytycznej (Mutex SHM)

        if (shm->ewakuacja || shm->sklep_zamkniety) {
            V(semid, 1);
            pthread_mutex_unlock(&monitor_mutex);
            break;
        }

        int klienci = shm->klienci_w_sklepie;
        int czynne = shm->czynne_kasy_samo;

        // Reguła K: 1 kasa na 10 klientów (min 3)
        int potrzebne = (klienci / KLIENTOW_NA_KASE) + 1;
        if (potrzebne < ZAWSZE_OTWARTE) potrzebne = ZAWSZE_OTWARTE; // min 3
        if (potrzebne > KASY_SAMOOBSLUGA) potrzebne = KASY_SAMOOBSLUGA; // max 6

        // Dostosowanie kas samoobsługowych
        if (czynne != potrzebne) {
            shm->czynne_kasy_samo = potrzebne;
            for (int i = 0; i < KASY_SAMOOBSLUGA; i++) {
                if (i < potrzebne) {
                    shm->kasy_samo[i].czynna = true;
                } else {
                    // Zamykamy tylko jeśli nikt nie jest obsługiwany
                    if (!shm->kasy_samo[i].zajeta) {
                        shm->kasy_samo[i].czynna = false;
                    }
                }
            }
        }

        // Obsługa Kasy Stacjonarnej 1 (Otwórz jeśli kolejka > 3)
        if (!shm->kasy_stacjonarne[0].otwarta && shm->kasy_stacjonarne[0].klienci_w_kolejce > 3) {
            shm->kasy_stacjonarne[0].otwarta = true;
        } 
        else if (shm->kasy_stacjonarne[0].otwarta && shm->kasy_stacjonarne[0].klienci_w_kolejce == 0) {
            shm->kasy_stacjonarne[0].otwarta = false;
        }

        V(semid, 1); // Koniec 
        pthread_mutex_unlock(&monitor_mutex);

        sleep(1); 
    }
    return NULL;
}

// --- Funkcja Sprzątająca (Cleanup) ---
void sprzatanie() {
    printf("\n[MAIN] Zamykanie symulacji... Sprzątanie.\n");

    // 1. Ustaw flagę końca w SHM
    if (shm != NULL) {
        // Próbujemy ustawić flagi, ale bez czekania na semafor 
        shm->sklep_zamkniety = true;
        shm->ewakuacja = true; 
    }

    // 2. Zabij procesy pomocnicze
    if (pid_kierownik > 0) kill(pid_kierownik, SIGTERM);
    if (pid_pracownik > 0) kill(pid_pracownik, SIGTERM);

    // 3. Wyślij SIGTERM do wszystkich procesów potomnych
    kill(0, SIGTERM);

    // 4. chwilę na reakcję
    usleep(500000); 

    // 5. cczyszczenie (SIGKILL) aby wait() nie wisiał
    kill(0, SIGKILL);

    // 6. Czekaj na zombie
    while (wait(NULL) > 0);

    // 7. Usuń IPC bezpośrednio
    if (shm != NULL) odlacz_pamiec(shm);
    
    // Usuwamy semafory
    if (semctl(semid, 0, IPC_RMID) == -1) {
//
    } else {
        printf("[MAIN] Semafory usunięte.\n");
    }

    // Usuwamy pamięć
    if (shmctl(shmid, IPC_RMID, NULL) == -1) {
    } else {
        printf("[MAIN] Pamięć usunięta.\n");
    }

    // Usuwamy kolejkę
    if (msgctl(msgid, IPC_RMID, NULL) == -1) {
    } else {
        printf("[MAIN] Kolejka usunięta.\n");
    }
    
    printf("[MAIN] Zasoby zwolnione. Koniec.\n");
}

int main(int argc, char* argv[]) {
    srand(time(NULL));

    // Obsługa sygnałów 
    struct sigaction sa;
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; 
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    // 1. Inicjalizacja IPC
    semid = utworz_semafory();
    shmid = utworz_pamiec();
    msgid = utworz_kolejke();
    shm = dolacz_pamiec(shmid);

    // 2. Inicjalizacja stanu początkowego
    P(semid, 1);
    shm->klienci_w_sklepie = 0;
    shm->sklep_zamkniety = false;
    shm->ewakuacja = false;
    shm->czynne_kasy_samo = ZAWSZE_OTWARTE;
    shm->czas_startu = time(NULL);
    shm->kolejka_samo = 0;
    
    for(int i=0; i<KASY_SAMOOBSLUGA; i++) {
        shm->kasy_samo[i].id = i;
        shm->kasy_samo[i].czynna = (i < ZAWSZE_OTWARTE);
        shm->kasy_samo[i].zajeta = false;
        shm->kasy_samo[i].zablokowana = false;
    }
    for(int i=0; i<KASY_STACJONARNE; i++) {
        shm->kasy_stacjonarne[i].id = i;
        shm->kasy_stacjonarne[i].otwarta = (i == 0); 
        shm->kasy_stacjonarne[i].klienci_w_kolejce = 0;
    }
    V(semid, 1);

    utworz_katalog_raportow();
    wyczysc_katalog_raportow(); 

    // Konwersja ID do stringów
    char s_sem[16], s_shm[16], s_msg[16];
    sprintf(s_sem, "%d", semid);
    sprintf(s_shm, "%d", shmid);
    sprintf(s_msg, "%d", msgid);

    // 3. Uruchomienie KIEROWNIKA
    pid_kierownik = fork();
    if (pid_kierownik == 0) {
        execl("./kierownik", "kierownik", s_sem, s_shm, s_msg, NULL);
        perror("execl kierownik"); exit(1);
    }

    // 4. Uruchomienie PRACOWNIKA
    pid_pracownik = fork();
    if (pid_pracownik == 0) {
        execl("./pracownik", "pracownik", s_sem, s_shm, s_msg, NULL);
        perror("execl pracownik"); exit(1);
    }

    // 5. Wątki (Wizualizacja i Monitor)
    pthread_t th_viz, th_monitor;
    bool visual_mode = (argc > 1 && strcmp(argv[1], "--visual") == 0);
    int utworzonych_klientow = 0;

    VizArgs vargs;
    vargs.semid = semid;
    vargs.shmid = shmid;
    vargs.running = (volatile bool*)&keep_running;
    vargs.kierownik_pid = pid_kierownik;
    vargs.utworzonych_klientow = (volatile int*)&utworzonych_klientow;

    if (visual_mode) {
        pthread_create(&th_viz, NULL, watek_wizualizacja, &vargs);
    } else {
        printf("[MAIN] Start symulacji (tryb tekstowy). Użyj --visual dla TUI.\n");
    }
    
    pthread_create(&th_monitor, NULL, monitor_kas, NULL);

    // 6. Pętla Generowania Klientów
    while (keep_running && utworzonych_klientow < MAX_KLIENTOW) {
        if (shm->ewakuacja) break;

        pid_t pid = fork();
        if (pid == 0) {
            char s_id[16];
            sprintf(s_id, "%d", utworzonych_klientow + 1);
            execl("./klient", "klient", s_sem, s_shm, s_msg, s_id, NULL);
            perror("execl klient"); exit(1);
        }
        
        utworzonych_klientow++;
        usleep(200000 + rand() % 600000);
    }

    // 7. Oczekiwanie na koniec
    while (keep_running) {
        sleep(1);
        if (utworzonych_klientow >= MAX_KLIENTOW && shm->klienci_w_sklepie == 0) {
            keep_running = 0;
        }
        if (shm->ewakuacja && shm->klienci_w_sklepie == 0) {
            keep_running = 0;
        }
    }

    // 8. Sprzątanie
    if (visual_mode) pthread_join(th_viz, NULL);
    pthread_join(th_monitor, NULL);
    
    // Wyświetl raport końcowy
    printf("\n========== RAPORT KONCOWY ==========\n");
    P(semid, 1);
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
    printf("KASY SAMOOBSLUGOWE:\n");
    printf("  Czynnych na koniec:    %d/%d\n", shm->czynne_kasy_samo, KASY_SAMOOBSLUGA);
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
    V(semid, 1);
    
    sprzatanie();

    return 0;
}