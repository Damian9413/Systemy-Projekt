// src/pracownik.c
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

int semid, msgid;
PamiecDzielona* shm;
volatile int running = 1;

void handler(int sig) {
    (void)sig;
    running = 0;
}

// Wątek A: Weryfikacja Wieku
void* watek_weryfikacja(void* arg) {
    (void)arg;
    Wiadomosc msg;
    while(running) {
        // Odbieramy tylko typ MSG_WERYFIKACJA_WIEKU
        // IPC_NOWAIT pozwala sprawdzić czy running nadal true
        if (msgrcv(msgid, &msg, sizeof(Wiadomosc)-sizeof(long), MSG_WERYFIKACJA_WIEKU, IPC_NOWAIT) != -1) {
            // Symulacja sprawdzania
            sleep(2); 
            
            P(semid, 1);
            shm->total_weryfikacje_alkohol++;
            V(semid, 1);

            // Odesłanie potwierdzenia (typ = PID klienta)
            msg.typ = msg.klient_pid;
            wyslij_wiadomosc(msgid, &msg);
        } else {
            sleep(0.1); // 100ms
        }
    }
    return NULL;
}

// Wątek B: Naprawa Kas
void* watek_awaria(void* arg) {
    (void)arg;
    Wiadomosc msg;
    while(running) {
        if (msgrcv(msgid, &msg, sizeof(Wiadomosc)-sizeof(long), MSG_BLOKADA_KASY, IPC_NOWAIT) != -1) {
            // Symulacja naprawy
            sleep(3);

            P(semid, 1);
            shm->total_blokady_kas++;
            // Odblokowanie kasy w SHM
            shm->kasy_samo[msg.kasa_id].zablokowana = false;
            V(semid, 1);

            // Potwierdzenie
            msg.typ = msg.klient_pid;
            wyslij_wiadomosc(msgid, &msg);
        } else {
            usleep(100000);
        }
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc != 4) return 1;

    semid = atoi(argv[1]);
    int shmid = atoi(argv[2]);
    msgid = atoi(argv[3]);

    shm = dolacz_pamiec(shmid);
    signal(SIGTERM, handler);

    pthread_t t1, t2;
    pthread_create(&t1, NULL, watek_weryfikacja, NULL);
    pthread_create(&t2, NULL, watek_awaria, NULL);

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    odlacz_pamiec(shm);
    return 0;
}