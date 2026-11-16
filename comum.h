#ifndef ENTREGA_COMUM_H
#define ENTREGA_COMUM_H

#include <unistd.h> /* pid_t e ssize_t em POSIX */
#include <time.h>

/* Limites e valores do enunciado. */
#define TAM_TIPO 12
#define TAM_CORPO_PEDIDO 50
#define MAX_LOCAL 15
#define MAX_ESTAFETAS 20
#define MAX_PENDENTES 30
#define MAX_PEDIDOS (MAX_PENDENTES + MAX_ESTAFETAS)
#define PRAZO_PADRAO 30
#define ESTAFETAS_PADRAO 10
#define INTMIN_PADRAO 2
#define INTMAX_PADRAO 10
#define BINDIR_PADRAO "."
#define NOME_TARIFADOR "tarifador"

/* Opcoes do projeto, nao limites impostos pelo enunciado. */
#define MAX_USERNAME 31
#define TAM_CAMINHO 256
#define TAM_TEXTO 256
#define TAM_LINHA 512
/* Todos os bits unsigned a 1; retirar o bit de sinal antes de converter.
 * Limite de int no Linux, sem depender de limits.h. */
#define MAX_INTEIRO ((int)(~0U >> 1))
#define MARCADOR_CENTRAL "/tmp/entrega_so_central.lock"

typedef enum {
    PEDIDO_POR_ATRIBUIR, PEDIDO_EM_CURSO, PEDIDO_CONCLUIDO,
    PEDIDO_EXPIRADO, PEDIDO_PERDIDO
} EstadoPedido;

typedef struct {
    int ativo;
    int id;
    char origem[MAX_LOCAL + 1];
    char destino[MAX_LOCAL + 1];
    double peso, distancia, valor;
    EstadoPedido estado;
    int indice_estafeta; /* -1 quando nao atribuido */
    time_t limite_aceitacao;
    int segundos_restantes; /* congelados quando aceite */
} Pedido;

typedef struct {
    unsigned long recebidos, atribuidos, concluidos, expirados, perdidos;
    double valor_concluido;
} Estatisticas;

#endif
