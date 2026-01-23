#include "../include/visualization.h"
#include "../include/config.h"
#include "../include/ipc.h"
#include <stdio.h>
#include <time.h>
#include <string.h>
#include <unistd.h>
#include <sys/shm.h>
#include <sys/sem.h>

// czysci ekran
void clear_screen() {
    printf("\033[2J\033[H");
    fflush(stdout);
}

// naglowek z czasem
void draw_header(time_t czas_startu) {
    time_t teraz = time(NULL);
    int elapsed = (int)difftime(teraz, czas_startu);
    int min = elapsed / 60;
    int sec = elapsed % 60;
    
    printf(COLOR_BOLD);
    printf("================================================================\n");
    printf("                    DYSKONT - WIZUALIZACJA                     \n");
    printf("                    Czas: %02d:%02d                            \n", min, sec);
    printf("================================================================\n");
    printf(COLOR_RESET);
    printf("\n");
}

// info o klientach
void draw_clients_info(PamiecDzielona* shm, int utworzonych) {
    printf("+---------------------------------------------------------------+\n");
    printf("| KLIENCI                                                       |\n");
    printf("+---------------------------------------------------------------+\n");
    printf("| Utworzonych:      %-3d                                       |\n", 
           utworzonych);
    printf("| W sklepie:        %-3d / %-3d                                 |\n", 
           shm->klienci_w_sklepie, MAX_KLIENTOW);
    printf("| Obsluzonych:      %-3d                                        |\n", 
           shm->total_klienci_obsluzeni);
    
    // policz kolejki dynamicznie
    int kolejka_samo = 0;
    for (int i = 0; i < KASY_SAMOOBSLUGA; i++) {
        if (shm->kasy_samo[i].czynna && shm->kasy_samo[i].zajeta) {
            kolejka_samo++;
        }
    }
    
    printf("| Czekaja na samo:  %-3d                                        |\n", 
           shm->kolejka_samo);
    printf("| Czekaja na #1:    %-3d                                        |\n", 
           shm->kasy_stacjonarne[0].klienci_w_kolejce);
    printf("| Czekaja na #2:    %-3d                                        |\n", 
           shm->kasy_stacjonarne[1].klienci_w_kolejce);
    printf("+---------------------------------------------------------------+\n");
    printf("\n");
}

// kasy samo
void draw_selfservice_registers(PamiecDzielona* shm) {
    printf("+---------------------------------------------------------------+\n");
    printf("| KASY SAMOOBSLUGOWE                                   [6 kas] |\n");
    printf("+---------------------------------------------------------------+\n");
    
    for (int i = 0; i < KASY_SAMOOBSLUGA; i++) {
        KasaSamo* kasa = &shm->kasy_samo[i];
        
        printf("| [%d] ", i + 1);
        
        // status czynna/zamknieta i zajeta/wolna w jednej linii
        if (kasa->czynna) {
            if (kasa->zajeta) {
                printf(COLOR_GREEN "CZYNNA" COLOR_RESET " " COLOR_YELLOW "ZAJETA" COLOR_RESET);
                printf("   (PID: %d)", kasa->obslugiwany_klient);
                // dopelnienie
                int pid_len = snprintf(NULL, 0, "%d", kasa->obslugiwany_klient);
                for (int j = 0; j < 33 - pid_len; j++) printf(" ");
            } else {
                printf(COLOR_GREEN "CZYNNA" COLOR_RESET " WOLNA  ");
                for (int j = 0; j < 42; j++) printf(" ");
            }
        } else {
            printf(COLOR_RED "ZAMKNIETA" COLOR_RESET);
            for (int j = 0; j < 48; j++) printf(" ");
        }
        printf("|\n");
    }
    
    printf("+---------------------------------------------------------------+\n");
    printf("\n");
}

// kasy stacjonarne
void draw_stationary_registers(PamiecDzielona* shm) {
    printf("+---------------------------------------------------------------+\n");
    printf("| KASY STACJONARNE                                     [2 kasy]|\n");
    printf("+---------------------------------------------------------------+\n");
    
    for (int i = 0; i < KASY_STACJONARNE; i++) {
        KasaStacjonarna* kasa = &shm->kasy_stacjonarne[i];
        
        printf("| [%d] ", i + 1);
        
        if (kasa->otwarta) {
            printf(COLOR_GREEN "OTWARTA  " COLOR_RESET);
            printf(" (Kolejka: %d klientow)", kasa->klienci_w_kolejce);
        } else {
            printf(COLOR_RED "ZAMKNIETA" COLOR_RESET);
        }
        
        // dopelnienie
        int len = kasa->otwarta ? 
                  25 + snprintf(NULL, 0, "%d", kasa->klienci_w_kolejce) : 17;
        for (int j = len; j < 56; j++) {
            printf(" ");
        }
        printf("|\n");
    }
    
    printf("+---------------------------------------------------------------+\n");
    printf("\n");
}

// watki pracownika
void draw_worker_threads(PamiecDzielona* shm) {
    printf("+---------------------------------------------------------------+\n");
    printf("| PRACOWNIK - WATKI                                             |\n");
    printf("+---------------------------------------------------------------+\n");
    printf("| Weryfikacje wieku:  %-3d                                      |\n", 
           shm->total_weryfikacje_alkohol);
    printf("| Blokady kas:        %-3d                                      |\n", 
           shm->total_blokady_kas);
    printf("+---------------------------------------------------------------+\n");
    printf("\n");
}

// statystyki
void draw_statistics(PamiecDzielona* shm) {
    printf("+---------------------------------------------------------------+\n");
    printf("| STATYSTYKI                                                    |\n");
    printf("+---------------------------------------------------------------+\n");
    printf("| Sprzedane produkty:   %-4d                                    |\n", 
           shm->total_produkty_sprzedane);
    
    // srednia produktow na klienta
    float srednia = 0.0;
    if (shm->total_klienci_obsluzeni > 0) {
        srednia = (float)shm->total_produkty_sprzedane / shm->total_klienci_obsluzeni;
    }
    printf("| Srednia/klient:       %.2f                                    |\n", srednia);
    
    printf("| Klienci samo:         %-4d                                    |\n", 
           shm->klienci_samoobsluga);
    printf("| Klienci stacjonarna:  %-4d                                    |\n", 
           shm->klienci_stacjonarna);
    printf("+---------------------------------------------------------------+\n");
    printf("\n");
}

// sygnaly
void draw_signals(PamiecDzielona* shm, pid_t kierownik_pid) {
    printf("+---------------------------------------------------------------+\n");
    printf("| SYGNALY - Komendy w drugim terminalu:                        |\n");
    printf("+---------------------------------------------------------------+\n");
    
    if (shm->ewakuacja) {
        printf("| " COLOR_RED "EWAKUACJA! (SIGTERM)" COLOR_RESET);
        for (int i = 0; i < 37; i++) printf(" ");
        printf("|\n");
        printf("| Klienci opuszczaja sklep...");
        for (int i = 0; i < 33; i++) printf(" ");
        printf("|\n");
    } else {
        printf("| kill -SIGUSR1 %d  -> Otworz kase #2", kierownik_pid);
        int len = snprintf(NULL, 0, "%d", kierownik_pid);
        for (int i = 0; i < 24 - len; i++) printf(" ");
        printf("|\n");
        
        printf("| kill -SIGUSR2 %d  -> Zamknij kase #2", kierownik_pid);
        for (int i = 0; i < 23 - len; i++) printf(" ");
        printf("|\n");
        
        printf("| kill -SIGTERM %d  -> Ewakuacja", kierownik_pid);
        for (int i = 0; i < 31 - len; i++) printf(" ");
        printf("|\n");
    }
    
    printf("+---------------------------------------------------------------+\n");
    printf("\n");
}

// stopka
void draw_footer() {
    printf("[Ctrl+C] Zamknij sklep\n");
    fflush(stdout);
}

// glowny watek wizualizacji
void* watek_wizualizacja(void* arg) {
    VizArgs* args = (VizArgs*)arg;
    PamiecDzielona* shm = NULL;
    
    // dolacz do pamieci dzielonej
    shm = (PamiecDzielona*)shmat(args->shmid, NULL, 0);
    if (shm == (void*)-1) {
        perror("shmat w watku wizualizacji");
        pthread_exit(NULL);
    }
    
    // petla odswiezania co sekunde
    while (*args->running) {
        // blokada semafora - mutex na pamiec dzielona
        P(args->semid, 1);  // MUTEX pamięci dzielonej, NIE semafor sklepu!
        
        int utworzonych = *args->utworzonych_klientow;
        
        clear_screen();
        draw_header(shm->czas_startu);
        draw_clients_info(shm, utworzonych);
        draw_selfservice_registers(shm);
        draw_stationary_registers(shm);
        draw_worker_threads(shm);
        draw_statistics(shm);
        draw_signals(shm, args->kierownik_pid);
        draw_footer();
        
        V(args->semid, 1);
        
        sleep(1);
    }
    
    // odlacz pamiec
    shmdt(shm);
    
    printf("\n[WIZUALIZACJA] Zakonczono\n");
    pthread_exit(NULL);
}
