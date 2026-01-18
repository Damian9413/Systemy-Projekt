#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

int utworz_pamiec() {
    key_t key = ftok(".", 'M');
    int shmid = shmget(key, sizeof(PamiecDzielona), IPC_CREAT | 0666);
    
    if (shmid == -1) {
        perror("shmget");
        exit(1);
    }
    
    printf("[SHM] Utworzono pamięć (ID: %d, rozmiar: %lu)\n", 
           shmid, sizeof(PamiecDzielona));
    return shmid;
}

PamiecDzielona* dolacz_pamiec(int shmid) {
    PamiecDzielona* shm = (PamiecDzielona*) shmat(shmid, NULL, 0);
    
    if (shm == (void*)-1) {
        perror("shmat");
        exit(1);
    }
    
    return shm;
}

void odlacz_pamiec(PamiecDzielona* shm) {
    shmdt(shm);
}

void usun_pamiec(int shmid) {
    shmctl(shmid, IPC_RMID, NULL);
    printf("[SHM] Usunięto pamięć\n");
}