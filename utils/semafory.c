#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/sem.h>
#include <errno.h>
#include "../include/config.h"
#include "../include/ipc.h"

union semun {
    int val;
};

// 5 semaforow:
// [0] - miejsca w sklepie
// [1] - mutex pamieci dzielonej  
// [2] - wolne kasy samoobslugowe
// [3] - kasa stacjonarna #1
// [4] - kasa stacjonarna #2
int utworz_semafory() {
    key_t key = ftok(".", 'S');
    int semid = semget(key, 5, IPC_CREAT | 0666);  // 5 semaforow!

    if (semid == -1) {
        perror("semget");
        exit(1);
    }

    union semun arg;

    // [0] - miejsca w sklepie
    arg.val = MAX_KLIENTOW;
    semctl(semid, 0, SETVAL, arg);

    // [1] - mutex pamieci dzielonej
    arg.val = 1;
    semctl(semid, 1, SETVAL, arg);

    // [2] - wolne kasy samoobslugowe
    arg.val = KASY_SAMOOBSLUGA;
    semctl(semid, 2, SETVAL, arg);

    // [3] - kasa stacjonarna #1
    arg.val = 1;
    semctl(semid, 3, SETVAL, arg);

    // [4] - kasa stacjonarna #2
    arg.val = 1;
    semctl(semid, 4, SETVAL, arg);

    printf("[SEM] Utworzono 5 semaforow (ID: %d)\n", semid);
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
    if (semop(semid, &op, 1) == -1) {
        perror("semop V");
    }
}

void usun_semafory(int semid) {
    semctl(semid, 0, IPC_RMID);
    printf("[SEM] Usunieto semafory\n");
}