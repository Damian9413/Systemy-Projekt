#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <time.h>
#include <errno.h>
#include "../include/config.h"
#include "../include/struktury.h"

#define KATALOG_RAPORTOW "raporty"

// Tworzenie katalogu na raporty
void utworz_katalog_raportow() {
    struct stat st = {0};
    
    //czy katalog istnieje
    if (stat(KATALOG_RAPORTOW, &st) == -1) {
        // Nie istnieje - utwórz
        if (mkdir(KATALOG_RAPORTOW, 0755) == -1) {
            perror("mkdir raporty");
            fprintf(stderr, "OSTRZEŻENIE: Nie można utworzyć katalogu raportów\n");
        } else {
            printf("[PLIKI] Utworzono katalog: %s/\n", KATALOG_RAPORTOW);
        }
    }
}

//Czyszczenie starych raportów 
void wyczysc_katalog_raportow() {
    //printf("\n=== CZYSZCZENIE STARYCH RAPORTÓW ===\n");
    
    DIR* dir = opendir(KATALOG_RAPORTOW);
    if (dir == NULL) {
        if (errno == ENOENT) {
            printf("[PLIKI] Katalog %s/ nie istnieje - brak raportów do usunięcia\n", 
                   KATALOG_RAPORTOW);
            return;
        }
        perror("opendir raporty");
        return;
    }
    
    struct dirent* entry;
    int usuniete = 0;
    
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        
        // tylko pliki .txt
        if (strstr(entry->d_name, ".txt") != NULL) {
            char sciezka[512];
            snprintf(sciezka, sizeof(sciezka), "%s/%s", KATALOG_RAPORTOW, entry->d_name);
            
            if (unlink(sciezka) == -1) {
                perror("unlink raport");
                fprintf(stderr, "BŁĄD: Nie można usunąć: %s\n", sciezka);
            } else {
                printf("[PLIKI] Usunięto: %s\n", sciezka);
                usuniete++;
            }
        }
    }
    
    closedir(dir);
    
    if (usuniete > 0) {
        printf("[PLIKI] Wyczyszczono %d starych raportów\n", usuniete);
    } else {
        printf("[PLIKI] Brak starych raportów do usunięcia\n");
    }
}

//Zapis raportu zakupów
void zapisz_raport_zakupow(int nr_klienta, pid_t pid, 
                           Kategoria* koszyk, int liczba_produktow,
                           bool ma_alkohol, const char* typ_kasy, int nr_kasy,
                           time_t czas_start) {
    
    // Nazwa pliku: raporty/raport_klient_<nr>_<pid> .txt
    char nazwa_pliku[256];
    snprintf(nazwa_pliku, sizeof(nazwa_pliku), 
             "%s/raport_klient_%d_%d.txt", KATALOG_RAPORTOW, nr_klienta, pid);
    
    // Utwórz (creat = open z O_CREAT|O_WRONLY|O_TRUNC)
    int fd = creat(nazwa_pliku, 0644);
    if (fd == -1) {
        perror("creat raport");
        fprintf(stderr, "BŁĄD: Nie można utworzyć raportu: %s\n", nazwa_pliku);
        return;
    }
    
    printf("[KLIENT %d] Tworzę raport: %s\n", nr_klienta, nazwa_pliku);
    
    //zawartość raportu
    char buffer[2048];
    int offset = 0;
    
    // Nagłówek
    offset += snprintf(buffer + offset, sizeof(buffer) - offset,
        "========================================\n"
        "         RAPORT ZAKUPÓW\n"
        "========================================\n");
    
    // Data i czas
    time_t teraz = time(NULL);
    struct tm* tm_info = localtime(&teraz);
    char data_str[64];
    strftime(data_str, sizeof(data_str), "%Y-%m-%d %H:%M:%S", tm_info);
    
    offset += snprintf(buffer + offset, sizeof(buffer) - offset,
        "Data: %s\n"
        "Klient PID: %d\n"
        "Numer klienta: %d\n"
        "Kasa: %s #%d\n"
        "----------------------------------------\n",
        data_str, pid, nr_klienta, typ_kasy, nr_kasy);
    
    // Lista zakupów
    offset += snprintf(buffer + offset, sizeof(buffer) - offset,
        "LISTA ZAKUPÓW:\n");
    
    const char* nazwy[] = {"OWOCE", "WARZYWA", "PIECZYWO", "NABIAŁ", "ALKOHOL", "WĘDLINY"};
    double ceny[] = {12.50, 8.30, 5.20, 15.80, 45.00, 28.90};
    double suma = 0.0;
    
    for (int i = 0; i < liczba_produktow; i++) {
        double cena = ceny[koszyk[i]];
        suma += cena;
        
        offset += snprintf(buffer + offset, sizeof(buffer) - offset,
            "  %d. %-10s  %.2f PLN", 
            i + 1, nazwy[koszyk[i]], cena);
        
        if (koszyk[i] == ALKOHOL) {
            offset += snprintf(buffer + offset, sizeof(buffer) - offset,
                " (zweryfikowano wiek)");
        }
        
        offset += snprintf(buffer + offset, sizeof(buffer) - offset, "\n");
    }
    
    // Podsumowanie
    int czas_obslugi = (int)difftime(teraz, czas_start);
    
    offset += snprintf(buffer + offset, sizeof(buffer) - offset,
        "----------------------------------------\n"
        "Liczba produktów: %d\n"
        "Całkowita kwota: %.2f PLN\n"
        "Czas obsługi: %d sekund\n"
        "----------------------------------------\n"
        "Dziękujemy za zakupy!\n"
        "========================================\n",
        liczba_produktow, suma, czas_obslugi);
    
    // Zapis do pliku
    ssize_t written = write(fd, buffer, offset);
    if (written == -1) {
        perror("write raport");
        fprintf(stderr, "BŁĄD: Nie można zapisać raportu\n");
        close(fd);
        return;
    }
    
    if (written < offset) {
        fprintf(stderr, "OSTRZEŻENIE: Zapisano tylko %zd z %d bajtów\n", 
                written, offset);
    }
    
    // Zamykanie
    if (close(fd) == -1) {
        perror("close raport");
    }
    
    printf("[KLIENT %d] Raport zapisany (%zd bajtów)\n", nr_klienta, written);
}

// Wyświetlenie raportu klienta
void wyswietl_raport_klienta(int nr_klienta) {
    // Szukaj raporty/raport_klient_<nr>_*.txt
    DIR* dir = opendir(KATALOG_RAPORTOW);
    if (dir == NULL) {
        perror("opendir raporty");
        printf("BŁĄD: Nie można otworzyć katalogu raportów\n");
        return;
    }
    
    char szukany_prefix[64];
    snprintf(szukany_prefix, sizeof(szukany_prefix), "raport_klient_%d_", nr_klienta);
    
    struct dirent* entry;
    char znaleziony_plik[512] = {0};
    
    while ((entry = readdir(dir)) != NULL) {
        if (strstr(entry->d_name, szukany_prefix) != NULL) {
            snprintf(znaleziony_plik, sizeof(znaleziony_plik), 
                     "%s/%s", KATALOG_RAPORTOW, entry->d_name);
            break;
        }
    }
    
    closedir(dir);
    
    if (znaleziony_plik[0] == '\0') {
        printf("\nNie znaleziono raportu dla klienta #%d\n", nr_klienta);
        printf("Sprawdź czy ten klient istniał w symulacji.\n");
        return;
    }
    
    // plik do odczytu
    int fd = open(znaleziony_plik, O_RDONLY);
    if (fd == -1) {
        perror("open raport");
        printf("BŁĄD: Nie można otworzyć raportu: %s\n", znaleziony_plik);
        return;
    }
    
    printf("\n📄 Wyświetlam raport: %s\n\n", znaleziony_plik);
    
    //czytanie i wysw zawartość
    char buffer[4096];
    ssize_t bytes_read;
    
    while ((bytes_read = read(fd, buffer, sizeof(buffer) - 1)) > 0) {
        buffer[bytes_read] = '\0';  // null-terminate
        printf("%s", buffer);
    }
    
    if (bytes_read == -1) {
        perror("read raport");
        printf("\nBŁĄD: Nie można odczytać raportu\n");
    }
    
    // Zamknij plik
    if (close(fd) == -1) {
        perror("close raport");
    }
    
    printf("\n");
}
