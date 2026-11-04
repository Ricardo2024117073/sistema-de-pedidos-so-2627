#ifndef ENTREGA_CONFIG_H
#define ENTREGA_CONFIG_H

#include <stddef.h>
#include "comum.h"

typedef struct {
    int prazo_aceitacao;
    int max_estafetas;
    char bindir[TAM_CAMINHO];
    char central_pipe[TAM_CAMINHO];
} ConfigCentral;

int inteiro_positivo(const char *texto, int maximo, int *resultado);
/* Retorna 0 em sucesso, -1 com mensagem; nao altera saida em erro. */
int ler_config(int argc, char **argv, ConfigCentral *saida,
               char *erro, size_t tamanho);

#endif
