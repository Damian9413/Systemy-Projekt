#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "../include/config.h"
#include "../include/struktury.h"
#include "../include/ipc.h"


    void proces_klient(int semid, int shmid, int msgid, int nr_klienta) {
    pid_t moj_pid = getpid();
    
    printf("[KLIENT %d PID:%d] START\n", nr_klienta, moj_pid);
    
    // TODO: Tutaj będzie logika klienta
    
    printf("[KLIENT %d] KONIEC\n", nr_klienta);
    }
