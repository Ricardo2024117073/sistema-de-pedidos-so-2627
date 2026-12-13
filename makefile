CC = gcc
ARGS = -std=c11 -Wall -Wextra -Wpedantic -g -D_POSIX_C_SOURCE=200809L -pthread

all: central estafeta gerador

central: central.o comandos.o config.o
	$(CC) $(ARGS) central.o comandos.o config.o -o central

central.o: central.c central.h comandos.h config.h comum.h mensagens.h
	$(CC) $(ARGS) -c central.c -o central.o

comandos.o: comandos.c comandos.h config.h comum.h
	$(CC) $(ARGS) -c comandos.c -o comandos.o

config.o: config.c config.h comum.h
	$(CC) $(ARGS) -c config.c -o config.o

estafeta: estafeta.c estafeta.h comum.h mensagens.h
	$(CC) $(ARGS) estafeta.c -o estafeta

gerador: gerador.c comum.h mensagens.h config.h config.o
	$(CC) $(ARGS) gerador.c config.o -o gerador

clean:
	rm -f *.o central estafeta gerador

.PHONY: all clean
