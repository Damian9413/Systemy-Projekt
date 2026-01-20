#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <pthread.h>
#include <errno.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

// Globalne ID do sprzatania
int semid, shmid, msgid;

// Mutex dla wątku (ochrona dostępu do pamięci dzielonej)
pthread_mutex_t monitor_mutex = PTHREAD_MUTEX_INITIALIZER;

void cleanup() {
    printf("\n=== SPRZATANIE ===\n");
    usun_semafory(semid);
    usun_pamiec(shmid);
    usun_kolejke(msgid);
}

// ===== WĄTEK MONITORUJĄCY KASY =====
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
        
        // === SYNCHRONIZACJA PRZEZ MUTEX ===
        pthread_mutex_lock(&monitor_mutex);
        
        P(semid, 1);  // mutex pamięci dzielonej
        
        int klienci = shm->klienci_w_sklepie;
        int czynne_kasy = shm->czynne_kasy_samo;
        int kolejka_kasa1 = shm->kasy_stacjonarne[0].klienci_w_kolejce;
        bool kasa1_otwarta = shm->kasy_stacjonarne[0].otwarta;
        
        // === REGUŁA K: Na każdych K klientów min. 1 kasa ===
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
                        printf("[WĄTEK MONITOR] ✅ OTWARTO kasę samoobsługową #%d (klienci: %d)\n", 
                               i + 1, klienci);
                    }
                }
            } else {
                // Zamknij nadmiarowe kasy (tylko wolne)
                for (int i = KASY_SAMOOBSLUGA - 1; i >= ZAWSZE_OTWARTE && czynne_kasy > potrzebne_kasy; i--) {
                    if (shm->kasy_samo[i].czynna && !shm->kasy_samo[i].zajeta) {
                        shm->kasy_samo[i].czynna = false;
                        czynne_kasy--;
                        printf("[WĄTEK MONITOR] ❌ ZAMKNIĘTO kasę samoobsługową #%d (klienci: %d)\n", 
                               i + 1, klienci);
                    }
                }
            }
            shm->czynne_kasy_samo = czynne_kasy;
        }
        
        // === KASA STACJONARNA #1: Otwórz gdy >3 klientów w kolejce ===
        if (!kasa1_otwarta && kolejka_kasa1 > 3) {
            shm->kasy_stacjonarne[0].otwarta = true;
            printf("[WĄTEK MONITOR] 🏪 OTWARTO kasę stacjonarną #1 (kolejka: %d)\n", 
                   kolejka_kasa1);
        }
        
        V(semid, 1);
        pthread_mutex_unlock(&monitor_mutex);
        
        // === RAPORT CO 10 CYKLI (10 sekund) ===
        if (cykl % 10 == 0) {
            printf("[WĄTEK MONITOR] Raport: %d klientów, %d kas samo, kolejka kasa#1: %d\n",
                   klienci, czynne_kasy, kolejka_kasa1);
        }
        
        sleep(1);  // sprawdzaj co sekundę
    }
    
    odlacz_pamiec(shm);
    printf("[WĄTEK MONITOR] Zakończony\n");
    pthread_exit(NULL);
}

int main() {
    printf("=== DYSKONT - START ===\n");
    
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
    
    printf("\n=== STAN POCZATKOWY ===\n");
    printf("Kasy samoobslugowe czynne: %d/%d\n", shm->czynne_kasy_samo, KASY_SAMOOBSLUGA);
    printf("Kasa stacjonarna #1: OTWARTA\n");
    printf("Kasa stacjonarna #2: ZAMKNIETA (sygnal otwiera)\n");
    
    // === URUCHOM WĄTEK MONITORUJĄCY ===
    printf("\n=== URUCHAMIAM WĄTEK MONITORUJĄCY KASY ===\n");
    pthread_t monitor_thread;
    bool monitor_running = true;
    
    MonitorArgs monitor_args;
    monitor_args.semid = semid;
    monitor_args.shmid = shmid;
    monitor_args.running = &monitor_running;
    
    int ret = pthread_create(&monitor_thread, NULL, monitor_kas, &monitor_args);
    if (ret != 0) {
        errno = ret;
        perror("pthread_create monitor");
        odlacz_pamiec(shm);
        cleanup();
        return 1;
    }
    printf("[MAIN] Wątek monitorujący uruchomiony\n");
    
    // === URUCHOM KIEROWNIKA ===
    printf("\n=== URUCHAMIAM KIEROWNIKA ===\n");
    pid_t kierownik_pid = fork();
    if (kierownik_pid == -1) {
        perror("fork kierownik");
        cleanup();
        return 1;
    }
    if (kierownik_pid == 0) {
        // PROCES DZIECKA - uruchom program kierownika
        char semid_str[20], shmid_str[20], msgid_str[20];
        sprintf(semid_str, "%d", semid);
        sprintf(shmid_str, "%d", shmid);
        sprintf(msgid_str, "%d", msgid);
        
        execl("./kierownik", "kierownik", semid_str, shmid_str, msgid_str, NULL);
        
        // Jeśli exec się nie powiódł (tylko wtedy dochodzimy tutaj)
        perror("execl kierownik");
        exit(1);
    }
    printf("[MAIN] Kierownik PID: %d (uruchomiony przez exec)\n", kierownik_pid);
    
    // === URUCHOM PRACOWNIKA ===
    printf("\n=== URUCHAMIAM PRACOWNIKA ===\n");
    pid_t pracownik_pid = fork();
    if (pracownik_pid == -1) {
        perror("fork pracownik");
        kill(kierownik_pid, SIGTERM);
        cleanup();
        return 1;
    }
    if (pracownik_pid == 0) {
        // PROCES DZIECKA - uruchom program pracownika
        char semid_str[20], shmid_str[20], msgid_str[20];
        sprintf(semid_str, "%d", semid);
        sprintf(shmid_str, "%d", shmid);
        sprintf(msgid_str, "%d", msgid);
        
        execl("./pracownik", "pracownik", semid_str, shmid_str, msgid_str, NULL);
        
        // Jeśli exec się nie powiódł
        perror("execl pracownik");
        exit(1);
    }
    printf("[MAIN] Pracownik PID: %d (uruchomiony przez exec)\n", pracownik_pid);
    
    sleep(1);  // chwila na start
    
    // === URUCHOM KLIENTOW ===
    int LICZBA_KLIENTOW = 20;
    printf("\n=== TWORZE %d KLIENTOW ===\n", LICZBA_KLIENTOW);
    
    for (int i = 1; i <= LICZBA_KLIENTOW; i++) {
        pid_t pid = fork();
        if (pid == -1) {
            perror("fork klient");
            fprintf(stderr, "OSTRZEŻENIE: Nie udało się utworzyć klienta %d\n", i);
            continue;  // próbuj dalej z innymi klientami
        }
        if (pid == 0) {
            // PROCES DZIECKA - uruchom program klienta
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
        printf("[MAIN] Klient %d, PID: %d (uruchomiony przez exec)\n", i, pid);
        usleep(200000);  // 0.2s miedzy klientami
    }
    
    // Czekaj na wszystkich klientow
    printf("\n[MAIN] Czekam na klientow...\n");
    for (int i = 0; i < LICZBA_KLIENTOW; i++) {
        wait(NULL);
    }
    printf("[MAIN] Wszyscy klienci zakonczyli\n");
    
    // === ZAMYKANIE SKLEPU ===
    printf("\n[MAIN] Zamykam sklep (koniec dnia)\n");
    
    // Zatrzymaj wątek monitorujący
    printf("[MAIN] Zatrzymuję wątek monitorujący...\n");
    monitor_running = false;
    
    ret = pthread_join(monitor_thread, NULL);
    if (ret != 0) {
        errno = ret;
        perror("pthread_join monitor");
    } else {
        printf("[MAIN] Wątek monitorujący zakończony\n");
    }
    
    P(semid, 1);
    shm->sklep_zamkniety = true;
    V(semid, 1);
    
    // Wybudz pracownika
    Wiadomosc wake;
    wake.typ = MSG_RAPORT;
    wake.klient_pid = 0;
    wyslij_wiadomosc(msgid, &wake);
    
    wait(NULL);  // czekaj na pracownika
    printf("[MAIN] Pracownik zakonczyl\n");
    
    // Zakoncz kierownika
    kill(kierownik_pid, SIGTERM);
    wait(NULL);
    printf("[MAIN] Kierownik zakonczyl\n");
    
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
    printf("====================================\n");
    
    printf("\nNacisnij Enter aby zakonczyc...\n");
    getchar();
    
    // Sprzatanie
    odlacz_pamiec(shm);
    cleanup();
    
    return 0;
}