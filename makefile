CC = gcc
CPPFLAGS = -D_POSIX_C_SOURCE=200809L
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g
OBJ = central.o config.o comandos.o

all: central

central: $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) -o $@

central.o: central.c central.h comum.h config.h comandos.h mensagens.h estafeta.h
config.o: config.c config.h comum.h
comandos.o: comandos.c comandos.h config.h comum.h

clean:
	rm -f $(OBJ) central

.PHONY: all clean
