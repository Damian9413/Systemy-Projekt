#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdbool.h>
#include <pthread.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

// Struktura dla wątków pracownika
typedef struct {
    int semid;
    int shmid;
    int msgid;
    long typ_wiadomosci;  // MSG_WERYFIKACJA_WIEKU lub MSG_BLOKADA_KASY
    bool* running;
} PracownikArgs;

// ===== WĄTEK: Weryfikacja wieku =====
void* watek_weryfikacja(void* arg) {
    PracownikArgs* args = (PracownikArgs*)arg;
    int msgid = args->msgid;
    bool* running = args->running;
    pid_t moj_pid = getpid();
    
    printf("[WĄTEK WERYFIKACJA TID:%lu] Uruchomiony\n", pthread_self());
    
    while (*running) {
        Wiadomosc msg;
        
        // Używamy msgrcv z IPC_NOWAIT żeby nie blokować
        errno = 0;
        if (msgrcv(msgid, &msg, sizeof(Wiadomosc) - sizeof(long), 
                   MSG_WERYFIKACJA_WIEKU, IPC_NOWAIT) == -1) {
            if (errno == ENOMSG) {
                // Brak wiadomości - czekaj chwilę
                usleep(100000);  // 0.1s
                continue;
            }
            if (errno != EINTR) {
                perror("msgrcv weryfikacja");
            }
            continue;
        }
        
        printf("[WĄTEK WERYFIKACJA] Weryfikacja wieku - klient PID:%d, kasa #%d\n",
               msg.klient_pid, msg.kasa_id + 1);
        
        printf("[WĄTEK WERYFIKACJA] Sprawdzam dokument...\n");
        sleep(2);
        
        printf("[WĄTEK WERYFIKACJA] Wiek zweryfikowany!\n");
        
        // Wyślij odpowiedź
        Wiadomosc odpowiedz;
        odpowiedz.typ = msg.klient_pid;
        odpowiedz.kasa_id = msg.kasa_id;
        odpowiedz.klient_pid = moj_pid;
        sprintf(odpowiedz.info, "Weryfikacja OK");
        
        wyslij_wiadomosc(msgid, &odpowiedz);
        printf("[WĄTEK WERYFIKACJA] Wysłano potwierdzenie\n\n");
    }
    
    printf("[WĄTEK WERYFIKACJA] Zakończony\n");
    pthread_exit(NULL);
}

// ===== WĄTEK: Blokady kas =====
void* watek_blokady(void* arg) {
    PracownikArgs* args = (PracownikArgs*)arg;
    int semid = args->semid;
    int shmid = args->shmid;
    int msgid = args->msgid;
    bool* running = args->running;
    pid_t moj_pid = getpid();
    
    printf("[WĄTEK BLOKADY TID:%lu] Uruchomiony\n", pthread_self());
    
    PamiecDzielona* shm = dolacz_pamiec(shmid);
    
    while (*running) {
        Wiadomosc msg;
        
        // Odbierz wiadomość typu MSG_BLOKADA_KASY (nieblokująco)
        errno = 0;
        if (msgrcv(msgid, &msg, sizeof(Wiadomosc) - sizeof(long), 
                   MSG_BLOKADA_KASY, IPC_NOWAIT) == -1) {
            if (errno == ENOMSG) {
                // Brak wiadomości - czekaj chwilę
                usleep(100000);  // 0.1s
                continue;
            }
            if (errno != EINTR) {
                perror("msgrcv blokady");
            }
            continue;
        }
        
        printf("[WĄTEK BLOKADY] Kasa #%d zablokowana! (klient PID:%d)\n",
               msg.kasa_id + 1, msg.klient_pid);
        
        printf("[WĄTEK BLOKADY] Naprawiam kasę...\n");
        sleep(2);
        
        // Odblokuj kasę
        P(semid, 1);
        shm->kasy_samo[msg.kasa_id].zablokowana = false;
        V(semid, 1);
        
        printf("[WĄTEK BLOKADY] Kasa #%d odblokowana!\n", msg.kasa_id + 1);
        
        // Wyślij odpowiedź
        Wiadomosc odpowiedz;
        odpowiedz.typ = msg.klient_pid;
        odpowiedz.kasa_id = msg.kasa_id;
        odpowiedz.klient_pid = moj_pid;
        sprintf(odpowiedz.info, "Kasa odblokowana");
        
        wyslij_wiadomosc(msgid, &odpowiedz);
        printf("[WĄTEK BLOKADY] Wysłano potwierdzenie\n\n");
    }
    
    odlacz_pamiec(shm);
    printf("[WĄTEK BLOKADY] Zakończony\n");
    pthread_exit(NULL);
}

void proces_pracownik(int semid, int shmid, int msgid) {
    pid_t moj_pid = getpid();
    printf("[PRACOWNIK PID:%d] Rozpoczynam pracę z 2 wątkami\n", moj_pid);
    
    PamiecDzielona* shm = dolacz_pamiec(shmid);
    
    // === URUCHOM 2 WĄTKI ===
    pthread_t watek_wer, watek_blok;
    bool running = true;
    
    PracownikArgs args_wer;
    args_wer.semid = semid;
    args_wer.shmid = shmid;
    args_wer.msgid = msgid;
    args_wer.typ_wiadomosci = MSG_WERYFIKACJA_WIEKU;
    args_wer.running = &running;
    
    PracownikArgs args_blok;
    args_blok.semid = semid;
    args_blok.shmid = shmid;
    args_blok.msgid = msgid;
    args_blok.typ_wiadomosci = MSG_BLOKADA_KASY;
    args_blok.running = &running;
    
    // Utwórz wątek weryfikacji
    int ret = pthread_create(&watek_wer, NULL, watek_weryfikacja, &args_wer);
    if (ret != 0) {
        errno = ret;
        perror("pthread_create weryfikacja");
        odlacz_pamiec(shm);
        return;
    }
    
    // Utwórz wątek blokad
    ret = pthread_create(&watek_blok, NULL, watek_blokady, &args_blok);
    if (ret != 0) {
        errno = ret;
        perror("pthread_create blokady");
        running = false;
        pthread_join(watek_wer, NULL);
        odlacz_pamiec(shm);
        return;
    }
    
    printf("[PRACOWNIK] Uruchomiono 2 wątki obsługi\n");
    
    // === GŁÓWNA PĘTLA - czekaj na sygnał zamknięcia ===
    while (true) {
        sleep(1);
        
        // Sprawdź czy koniec pracy
        if (shm->ewakuacja || shm->sklep_zamkniety) {
            printf("[PRACOWNIK] %s - kończę pracę\n", 
                   shm->ewakuacja ? "EWAKUACJA" : "Sklep zamknięty");
            break;
        }
    }
    
    // === ZATRZYMAJ WĄTKI ===
    printf("[PRACOWNIK] Zatrzymuję wątki...\n");
    running = false;
    
    ret = pthread_join(watek_wer, NULL);
    if (ret != 0) {
        errno = ret;
        perror("pthread_join weryfikacja");
    }
    
    ret = pthread_join(watek_blok, NULL);
    if (ret != 0) {
        errno = ret;
        perror("pthread_join blokady");
    }
    
    odlacz_pamiec(shm);
    printf("[PRACOWNIK] Zakończyłem pracę (wszystkie wątki zatrzymane)\n");
}