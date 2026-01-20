#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

// Deklaracja funkcji z klient.c
void proces_klient(int semid, int shmid, int msgid, int nr_klienta);

int main(int argc, char *argv[]) {
    // === WALIDACJA ARGUMENTÓW ===
    if (argc != 5) {
        fprintf(stderr, "BŁĄD: Nieprawidłowa liczba argumentów!\n");
        fprintf(stderr, "Użycie: %s <semid> <shmid> <msgid> <nr_klienta>\n", argv[0]);
        fprintf(stderr, "Otrzymano %d argumentów\n", argc - 1);
        return 1;
    }
    
    // === KONWERSJA ARGUMENTÓW ===
    errno = 0;
    int semid = atoi(argv[1]);
    int shmid = atoi(argv[2]);
    int msgid = atoi(argv[3]);
    int nr_klienta = atoi(argv[4]);
    
    // Walidacja czy konwersja się powiodła
    if (semid <= 0 || shmid <= 0 || msgid <= 0 || nr_klienta <= 0) {
        fprintf(stderr, "BŁĄD: Nieprawidłowe ID (muszą być > 0)\n");
        fprintf(stderr, "  semid=%d, shmid=%d, msgid=%d, nr=%d\n", 
                semid, shmid, msgid, nr_klienta);
        return 1;
    }
    
    // === URUCHOMIENIE PROCESU KLIENTA ===
    printf("[KLIENT_MAIN] Uruchamiam klienta #%d (PID:%d)\n", 
           nr_klienta, getpid());
    printf("[KLIENT_MAIN] IPC: semid=%d, shmid=%d, msgid=%d\n",
           semid, shmid, msgid);
    
    // Wywołaj główną funkcję klienta
    proces_klient(semid, shmid, msgid, nr_klienta);
    
    printf("[KLIENT_MAIN] Klient #%d zakończył działanie\n", nr_klienta);
    return 0;
}
