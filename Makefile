all: main kierownik pracownik klient

main: src/main.c utils/*.c
	gcc -o main src/main.c utils/*.c -lpthread -I include

kierownik: src/kierownik.c utils/*.c
	gcc -o kierownik src/kierownik.c utils/*.c -I include

pracownik: src/pracownik.c utils/*.c
	gcc -o pracownik src/pracownik.c utils/*.c -lpthread -I include

klient: src/klient.c utils/*.c
	gcc -o klient src/klient.c utils/*.c -I include

clean:
	rm -f main kierownik pracownik klient
	rm -f *.o