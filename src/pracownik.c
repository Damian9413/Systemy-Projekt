#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdbool.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"

void proces_pracownik(int semid, int shmid, int msgid) {
    pid_t moj_pid = getpid();
    printf("[PRACOWNIK PID:%d] Rozpoczynam pracę\n", moj_pid);
    
    PamiecDzielona* shm = dolacz_pamiec(shmid);
    
    while (true) {
        // Sprawdź czy ewakuacja
        if (shm->ewakuacja) {
            printf("[PRACOWNIK] Ewakuacja! Kończę pracę\n");
            break;
        }

        //czekamy na weryfikacje
        Wiadomosc msg;

        //odbieranie wiad
        odbierz_wiadomosc(msgid, &msg, MSG_WERYFIKACJA_WIEKU);
        
        printf("[PRACOWNIK] Otrzymałem prośbę o weryfikację od klienta PID:%d, kasa #%d\n",
               msg.klient_pid, msg.kasa_id);

        printf("[PRACOWNIK] Sprawdzam dokument...\n");
        sleep(2);
        
        printf("[PRACOWNIK] Wiek zweryfikowany! Klient może kontynuować\n");

        Wiadomosc odpowiedz;
        odpowiedz.typ = msg.klient_pid;  // Typ = PID klienta (żeby tylko on odebrał)
        odpowiedz.kasa_id = msg.kasa_id;
        odpowiedz.klient_pid = moj_pid;
        sprintf(odpowiedz.info, "Weryfikacja OK");
        
        wyslij_wiadomosc(msgid, &odpowiedz);
        
        printf("[PRACOWNIK] Wysłałem potwierdzenie do klienta\n\n");
    }
    
    odlacz_pamiec(shm);
    printf("[PRACOWNIK] Zakończyłem pracę\n");
}