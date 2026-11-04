#ifndef ENTREGA_CENTRAL_H
#define ENTREGA_CENTRAL_H

#include "config.h"

typedef struct {
    int ativo;
    char username[MAX_USERNAME + 1];
    pid_t pid;
    int id_pedido; /* 0 = livre; estado pertence exclusivamente a central */
    unsigned long entregas;
    double ganhos;
    char pipe_entrada[TAM_CAMINHO], pipe_saida[TAM_CAMINHO];
    int fd_entrada, fd_saida;
} RegistoEstafeta;

typedef struct {
    ConfigCentral config;
    Estatisticas stats;
    pid_t pid_tarifador;
    /* Modelos planeados, sem gestao operacional nesta meta. */
    Pedido pedidos[MAX_PEDIDOS];
    RegistoEstafeta estafetas[MAX_ESTAFETAS];
} Central;

#endif
