CC      = cc
CFLAGS  = -std=c11 -Wall -Wextra -pedantic -O2 -pthread

all: serveur client

serveur: server.c document.c protocole.c document.h protocole.h
	$(CC) $(CFLAGS) -o $@ server.c document.c protocole.c

client: client.c protocole.c protocole.h
	$(CC) $(CFLAGS) -o $@ client.c protocole.c

clean:
	rm -f serveur client

.PHONY: all clean
