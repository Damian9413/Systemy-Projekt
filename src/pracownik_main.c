#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

// Deklaracja funkcji z pracownik.c
void proces_pracownik(int semid, int shmid, int msgid);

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
    
    // === URUCHOMIENIE PROCESU PRACOWNIKA ===
    printf("[PRACOWNIK_MAIN] Uruchamiam pracownika (PID:%d)\n", getpid());
    printf("[PRACOWNIK_MAIN] IPC: semid=%d, shmid=%d, msgid=%d\n",
           semid, shmid, msgid);
    
    // Wywołaj główną funkcję pracownika
    proces_pracownik(semid, shmid, msgid);
    
    printf("[PRACOWNIK_MAIN] Pracownik zakończył działanie\n");
    return 0;
}
