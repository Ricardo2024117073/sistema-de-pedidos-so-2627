#ifndef ENTREGA_COMANDOS_H
#define ENTREGA_COMANDOS_H

#include "comum.h"
#include <stdio.h> /* declara size_t */

typedef enum {
    CMD_VAZIO, CMD_PEDIDO, CMD_STATS, CMD_ENCERRA,
    CMD_ESTAFETAS, CMD_PEDIDOS, CMD_PRAZO
} TipoComando;
typedef struct {
    TipoComando tipo;
    char origem[MAX_LOCAL + 1], destino[MAX_LOCAL + 1];
    double peso;
    int prazo;
} Comando;

int analisar_comando(const char *linha, Comando *saida, char *erro, size_t tam);

#endif
