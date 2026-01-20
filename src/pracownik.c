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
        
        // Czekamy na wiadomość
        Wiadomosc msg;
        odbierz_wiadomosc(msgid, &msg, 0);  // 0 = dowolny typ
        
        // Sprawdź typ wiadomości
        if (msg.typ == MSG_WERYFIKACJA_WIEKU) {
            // WERYFIKACJA ALKOHOLU
            printf("[PRACOWNIK] Otrzymałem prośbę o weryfikację od klienta PID:%d, kasa #%d\n",
                   msg.klient_pid, msg.kasa_id);
            
            printf("[PRACOWNIK] Sprawdzam dokument...\n");
            sleep(2);
            
            printf("[PRACOWNIK] Wiek zweryfikowany! Klient może kontynuować\n");
            
            Wiadomosc odpowiedz;
            odpowiedz.typ = msg.klient_pid;
            odpowiedz.kasa_id = msg.kasa_id;
            odpowiedz.klient_pid = moj_pid;
            sprintf(odpowiedz.info, "Weryfikacja OK");
            
            wyslij_wiadomosc(msgid, &odpowiedz);
            printf("[PRACOWNIK] Wysłałem potwierdzenie do klienta\n\n");
            
        } else if (msg.typ == MSG_BLOKADA_KASY) {
            // ODBLOKOWANIE KASY
            printf("[PRACOWNIK] Kasa #%d jest zablokowana! (klient PID:%d)\n",
                   msg.kasa_id, msg.klient_pid);
            
            printf("[PRACOWNIK] Naprawiam kasę #%d...\n", msg.kasa_id);
            sleep(2);
            
            P(semid, 1);
            shm->kasy_samo[msg.kasa_id].zablokowana = false;
            V(semid, 1);
            
            printf("[PRACOWNIK] Kasa #%d odblokowana!\n", msg.kasa_id);
            
            Wiadomosc odpowiedz;
            odpowiedz.typ = msg.klient_pid;
            odpowiedz.kasa_id = msg.kasa_id;
            odpowiedz.klient_pid = moj_pid;
            sprintf(odpowiedz.info, "Kasa odblokowana");
            
            wyslij_wiadomosc(msgid, &odpowiedz);
            printf("[PRACOWNIK] Wysłałem potwierdzenie\n\n");
        }
    }
    
    odlacz_pamiec(shm);
    printf("[PRACOWNIK] Zakończyłem pracę\n");
}