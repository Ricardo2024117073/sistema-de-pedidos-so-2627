CC = gcc
ARGS = -std=c11 -Wall -Wextra -Wpedantic -g -D_POSIX_C_SOURCE=200809L

all: central
run: central
	CENTRAL_PIPE="/tmp/pipe_central" ./central

central: central.o config.o comandos.o
	$(CC) $(ARGS) central.o config.o comandos.o -o central

central.o: central.c central.h comum.h config.h comandos.h mensagens.h estafeta.h
	$(CC) $(ARGS) -c central.c -o central.o

config.o: config.c config.h comum.h
	$(CC) $(ARGS) -c config.c -o config.o

comandos.o: comandos.c comandos.h config.h comum.h
	$(CC) $(ARGS) -c comandos.c -o comandos.o

clean:
	rm -f central.o config.o comandos.o central

.PHONY: all clean
