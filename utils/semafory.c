#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/sem.h>
#include <errno.h>
#include "../include/config.h"
#include "../include/ipc.h"

union semun { //w union pola dziela sie pamiecia
    int val;
};

//Tworzymy 3 semafory: miejsce w sklepie, pamiec dzielona, wolne kasy samoobslugowe
int utworz_semafory() {
    key_t key = ftok(".", 'S');
    int semid = semget(key, 4, IPC_CREAT | 0666);

    if (semid == -1) {
        perror("semget");
        exit(1);
    }

    union semun arg;

    //[0] - miejsca w sklepie
    arg.val = MAX_KLIENTOW;
    semctl(semid, 0, SETVAL, arg);

    //[1] - pamiec dzielona
    arg.val = 1;
    semctl(semid, 1, SETVAL, arg);

    //[2] - wolne kasy samoobslugowe
    arg.val = KASY_SAMOOBSLUGA;
    semctl(semid, 2, SETVAL, arg);

    //[3] - Kasa stacjonarna #1
     arg.val = 1;
    if (semctl(semid, 3, SETVAL, arg) == -1) {
        perror("Błąd inicjalizacji semafora [3]");
        return -1;
    }

    printf("Utworzono semafory z id: %d\n", semid);
    return semid;
}

void P(int semid, int sem_num) {
    struct sembuf op = {sem_num, -1, 0};
    while (semop(semid, &op, 1) == -1) {
        if (errno != EINTR) {
            perror("semop P");
            exit(1);
        }
    }
}

void V(int semid, int sem_num) {
    struct sembuf op = {sem_num, 1, 0};
    semop(semid, &op, 1);
}

void usun_semafory(int semid) {
    semctl(semid, 0, IPC_RMID);
    printf("[SEM] Usunięto semafory\n");
}
