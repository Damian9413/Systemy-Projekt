#ifndef STRUKTURY_H
#define STRUKTURY_H

#include <stdbool.h>
#include <sys/types.h>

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
    bool zablokowana;//losowo               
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
    int kolejka_samo;// Ile czeka do samoobsługi
    
    KasaSamo kasy_samo[6];
    KasaStacjonarna kasy_stacjonarne[2];
    
    int czynne_kasy_samo;// Dynamicznie zmieniane
    bool ewakuacja;// Sygnał 3

    //Staty
    int total_klienci_obsluzeni;
    int total_produkty_sprzedane;
    int total_weryfikacje_alkohol;
    int total_blokady_kas;
    int klienci_samoobsluga;
    int klienci_stacjonarna;
} PamiecDzielona;

//Wiadomosc
typedef struct {
    long typ;// 1=blokada, 2=weryfikacja, 3=raport
    int kasa_id;
    pid_t klient_pid;
    char info[256];
} Wiadomosc;

#endif
