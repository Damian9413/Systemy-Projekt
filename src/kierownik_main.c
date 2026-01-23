#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

// Deklaracja funkcji z kierownik.c
void proces_kierownik(int semid, int shmid, int msgid);

int main(int argc, char *argv[]) {
    // === WALIDACJA ARGUMENTÓW ===
    if (argc != 4) {
        fprintf(stderr, "BŁĄD: Nieprawidłowa liczba argumentów!\n");
        fprintf(stderr, "Użycie: %s <semid> <shmid> <msgid>\n", argv[0]);
        fprintf(stderr, "Otrzymano %d argumentów\n", argc - 1);
        return 1;
    }
    
    // === KONWERSJA ARGUMENTÓW ===
    errno = 0;
    int semid = atoi(argv[1]);
    int shmid = atoi(argv[2]);
    int msgid = atoi(argv[3]);
    
    // Walidacja
    if (semid <= 0 || shmid <= 0 || msgid <= 0) {
        fprintf(stderr, "BŁĄD: Nieprawidłowe ID (muszą być > 0)\n");
        fprintf(stderr, "  semid=%d, shmid=%d, msgid=%d\n", 
                semid, shmid, msgid);
        return 1;
    }
    
    // === URUCHOMIENIE PROCESU KIEROWNIKA ===
    printf("[KIEROWNIK_MAIN] Uruchamiam kierownika (PID:%d)\n", getpid());
    printf("[KIEROWNIK_MAIN] IPC: semid=%d, shmid=%d, msgid=%d\n",
           semid, shmid, msgid);
    
    // Wywołaj główną funkcję kierownika
    proces_kierownik(semid, shmid, msgid);
    
    printf("[KIEROWNIK_MAIN] Kierownik zakończył działanie\n");
    return 0;
}
