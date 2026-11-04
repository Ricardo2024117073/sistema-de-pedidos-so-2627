#include "comandos.h"
#include "config.h"
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int analisar_comando(const char *linha, Comando *saida, char *erro, size_t tam) {
    char copia[TAM_LINHA], *palavras[5], *p, *fim;
    int n = 0;
    Comando c = {0};
    if (strlen(linha) >= sizeof copia) {
        snprintf(erro, tam, "Linha demasiado longa.");
        return -1;
    }
    strcpy(copia, linha);
    p = strtok(copia, " \t\r\n");
    while (p && n < 5) {
        palavras[n++] = p;
        p = strtok(NULL, " \t\r\n");
    }
    if (!n) { *saida = c; return 0; }
    if (!strcmp(palavras[0], "pedido")) {
        if (n != 4 || strlen(palavras[1]) > MAX_LOCAL ||
            strlen(palavras[2]) > MAX_LOCAL) goto uso_pedido;
        errno = 0;
        c.peso = strtod(palavras[3], &fim);
        if (errno == ERANGE || *fim || !isfinite(c.peso) || c.peso <= 0)
            goto uso_pedido;
        c.tipo = CMD_PEDIDO;
        strcpy(c.origem, palavras[1]);
        strcpy(c.destino, palavras[2]);
    } else if (!strcmp(palavras[0], "prazo")) {
        if (n != 2 || inteiro_positivo(palavras[1], INT_MAX, &c.prazo)) {
            snprintf(erro, tam, "Uso: prazo <inteiro positivo>.");
            return -1;
        }
        c.tipo = CMD_PRAZO;
    } else {
        if (!strcmp(palavras[0], "stats")) c.tipo = CMD_STATS;
        else if (!strcmp(palavras[0], "encerra")) c.tipo = CMD_ENCERRA;
        else if (!strcmp(palavras[0], "estafetas")) c.tipo = CMD_ESTAFETAS;
        else if (!strcmp(palavras[0], "pedidos")) c.tipo = CMD_PEDIDOS;
        else {
            snprintf(erro, tam, "Comando desconhecido: %s.", palavras[0]);
            return -1;
        }
        if (n != 1) {
            snprintf(erro, tam, "O comando %s nao aceita parametros.", palavras[0]);
            return -1;
        }
    }
    *saida = c;
    return 0;
uso_pedido:
    snprintf(erro, tam, "Uso: pedido <origem> <destino> <peso positivo>; locais ate 15 caracteres.");
    return -1;
}
