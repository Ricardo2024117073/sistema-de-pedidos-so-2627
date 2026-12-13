#ifndef ENTREGA_ESTAFETA_H
#define ENTREGA_ESTAFETA_H
#include "comum.h"
/* So configuracao e canais: estado dos pedidos e ganhos pertence a central. */
typedef struct {
    char username[MAX_USERNAME + 1];
    char entrada[TAM_CAMINHO], saida[TAM_CAMINHO];
    int fd_entrada, fd_saida;
} Estafeta;
#endif
