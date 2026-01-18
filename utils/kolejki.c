#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <string.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

int utworz_kolejke() {
    key_t key = ftok(".", 'Q');
    int msgid = msgget(key, IPC_CREAT | 0666);
    
    if (msgid == -1) {
        perror("msgget");
        exit(1);
    }
    
    printf("[MSG] Utworzono kolejkę (ID: %d)\n", msgid);
    return msgid;
}

void wyslij_wiadomosc(int msgid, Wiadomosc* msg) {
    if (msgsnd(msgid, msg, sizeof(Wiadomosc) - sizeof(long), 0) == -1) {
        perror("msgsnd");
    }
}

void odbierz_wiadomosc(int msgid, Wiadomosc* msg, long typ) {
    if (msgrcv(msgid, msg, sizeof(Wiadomosc) - sizeof(long), typ, 0) == -1) {
        perror("msgrcv");
    }
}

void usun_kolejke(int msgid) {
    msgctl(msgid, IPC_RMID, NULL);
    printf("[MSG] Usunięto kolejkę\n");
}