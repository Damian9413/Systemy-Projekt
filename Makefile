CC = gcc
CFLAGS = -Wall -g -pthread
UTILS = utils/semafory.c utils/pamiec.c utils/kolejki.c utils/pliki.c utils/ui.c

# Kompiluj wszystkie 4 programy
all: dyskont klient pracownik kierownik

# Program główny (dyskont)
dyskont: src/main.c $(UTILS)
	$(CC) $(CFLAGS) -o dyskont src/main.c $(UTILS)

# Program klienta (osobny plik wykonywalny)
klient: src/klient_main.c src/klient.c $(UTILS)
	$(CC) $(CFLAGS) -o klient src/klient_main.c src/klient.c $(UTILS)

# Program pracownika (osobny plik wykonywalny)
pracownik: src/pracownik_main.c src/pracownik.c $(UTILS)
	$(CC) $(CFLAGS) -o pracownik src/pracownik_main.c src/pracownik.c $(UTILS)

# Program kierownika (osobny plik wykonywalny)
kierownik: src/kierownik_main.c src/kierownik.c $(UTILS)
	$(CC) $(CFLAGS) -o kierownik src/kierownik_main.c src/kierownik.c $(UTILS)

clean:
	rm -f dyskont klient pracownik kierownik *.o

run: all
	./dyskont