//Funkcje pomocnicze

#ifndef IPC_H
#define IPC_H

#include "struktury.h"

//Semafory
int utworz_semafory(); //zestaw
void P(int semid, int sem_num); //id zestawu semaforow, numer semafora
void V(int semid, int sem_num);
void usun_semafory(int semid);

//Pamiec dzielona
int utworz_pamiec();// Zwraca:(shmid - identyfikator segmentu pamięci dzielonej) Tworzy segment pamięci dzielonej w systemie
PamiecDzielona* dolacz_pamiec(int shmid); // "Podłącza" pamięć do procesu, żeby mógł z niej korzystać
void odlacz_pamiec(PamiecDzielona* shm); 
void usun_pamiec(int shmid);

//Kolejki
int utworz_kolejke(); //(msgid - identyfikator kolejki komunikatów)
void wyslij_wiadomosc(int msgid, Wiadomosc* msg); 
void odbierz_wiadomosc(int msgid, Wiadomosc* msg, long typ);
void usun_kolejke(int msgid);

#endif