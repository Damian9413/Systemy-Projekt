# Symulator Supermarketu "Dyskont" (Projekt SO)

Projekt zaliczeniowy z przedmiotu Systemy Operacyjne. Symulacja działania sklepu dyskontowego w środowisku Linux z wykorzystaniem mechanizmów IPC Systemu V oraz wątków POSIX.

## 📋 Opis projektu 
Program symuluje pracę sklepu, w którym współdziałają niezależne procesy:
* **Klienci**: Wchodzą, robią zakupy, wybierają kasę (samoobsługową lub stacjonarną).
* **Pracownik**: Obsługuje zgłoszenia (weryfikacja wieku przy zakupie alkoholu, awarie kas).
* **Kierownik**: Zarządza sklepem (otwieranie kas, ewakuacja).
* **System**: Zarządza logiką kas samoobsługowych (dynamiczne otwieranie/zamykanie wg liczby klientów).

## 🛠️ Wykorzystane technologie
* **Język**: C
* **Procesy**: `fork`, `exec`, `wait`
* **Wątki**: `pthread` (monitorowanie kas, obsługa zgłoszeń)
* **IPC**:
  * **Pamięć Dzielona**: Wspólny stan sklepu (liczniki, flagi).
  * **Semafory**: Synchronizacja dostępu (mutex) i kolejki.
  * **Kolejki Komunikatów**: Komunikacja Klient-Pracownik.

## 🚀 Jak uruchomić?

### Wymagania
System Linux (lub WSL) z kompilatorem `gcc` i biblioteką `pthread`.

### Kompilacja
W głównym katalogu projektu wykonaj polecenie:
```bash
make