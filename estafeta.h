#ifndef ENTREGA_ESTAFETA_H
#define ENTREGA_ESTAFETA_H

#include "comum.h"

/* Apenas planeado: nao existe estafeta.c nesta entrega.
 * Nao guarda pedidos, ganhos ou regras de atribuicao. */
typedef struct {
    char username[MAX_USERNAME + 1];
    char central_pipe[TAM_CAMINHO];
    char pipe_entrada[TAM_CAMINHO], pipe_saida[TAM_CAMINHO];
    int fd_entrada, fd_saida;
    int ligado;
} Estafeta;

#endif
