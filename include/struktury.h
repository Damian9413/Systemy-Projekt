#ifndef STRUKTURY_H
#define STRUKTURY_H

#include <stdbool.h>
#include <sys/types.h>
#include <time.h>

//Produkty
typedef enum {
    OWOCE,
    WARZYWA,
    PIECZYWO,
    NABIAL,
    ALKOHOL,
    WEDLINY
} Kategoria;

//Klient
typedef struct {
    pid_t pid;
    int liczba_produktow;
    Kategoria produkty[10];
    bool ma_alkohol;
} Klient;

//Kasa samo
typedef struct {
    int id;                         
    bool czynna;
    bool zajeta;
    bool zablokowana;               
    pid_t obslugiwany_klient;
} KasaSamo;

//Kasa stacjo
typedef struct {
    int id;                         
    bool otwarta;
    int klienci_w_kolejce;
} KasaStacjonarna;

//Pamiec dzielona
typedef struct {
    int klienci_w_sklepie;
    int kolejka_samo;
    
    KasaSamo kasy_samo[6];
    KasaStacjonarna kasy_stacjonarne[2];
    
    int czynne_kasy_samo;
    bool ewakuacja;         // sygnal 3 - natychmiastowe opuszczenie
    bool sklep_zamkniety;   // normalny koniec dnia

    //Staty
    int total_klienci_obsluzeni;
    int total_produkty_sprzedane;
    int total_weryfikacje_alkohol;
    int total_blokady_kas;
    int klienci_samoobsluga;
    int klienci_stacjonarna;
    
    // do wizualizacji
    char ostatni_sygnal[128];
    time_t czas_startu;
} PamiecDzielona;

//Wiadomosc
typedef struct {
    long typ;
    int kasa_id;
    pid_t klient_pid;
    char info[256];
} Wiadomosc;

//Argumenty dla wątku monitorującego
typedef struct {
    int semid;
    int shmid;
    bool* running;  // wskaźnik do flagi czy wątek ma działać
} MonitorArgs;

// argumenty dla watku wizualizacji
typedef struct {
    int semid;
    int shmid;
    volatile bool* running;
    pid_t kierownik_pid;
    volatile int* utworzonych_klientow;
} VizArgs;

#endif