CC = gcc
CFLAGS = -Wall -g

all: Projekt

Projekt: src/main.c utils/semafory.c utils/pamiec.c utils/kolejki.c
	$(CC) $(CFLAGS) -o dyskont src/main.c src/klient.c src/pracownik.c src/kierownik.c utils/semafory.c utils/pamiec.c utils/kolejki.c

clean:
	rm -f dyskont *.o

run: dyskont
	./dyskont