#ifndef ENTREGA_MENSAGENS_H
#define ENTREGA_MENSAGENS_H

#include "comum.h"

/* Planeamento obrigatorio da Meta 1. Nenhum FIFO e usado nesta fase.
 * Cada mensagem comeca por tipo[12], mas o tamanho depende do tipo.
 * Na meta final: escrever a mensagem inteira numa operacao atomica;
 * o recetor acumula os bytes do tipo e do corpo, mesmo em leituras parciais.
 * Estes structs sao para processos locais compilados com a mesma ABI. */
typedef struct { char tipo[TAM_TIPO]; char corpo[TAM_CORPO_PEDIDO]; } MsgPedido;

/* Registo no CENTRAL_PIPE: o estafeta propoe os dois caminhos e cria-os;
 * a central valida e confirma-os no canal central -> estafeta.
 * Nao ha um terceiro FIFO pessoal de bootstrap. */
typedef struct {
    char tipo[TAM_TIPO]; /* RegistoEst */
    char username[MAX_USERNAME + 1];
    pid_t pid;
    char pipe_entrada[TAM_CAMINHO]; /* central -> estafeta */
    char pipe_saida[TAM_CAMINHO];   /* estafeta -> central */
} MsgRegisto;
typedef struct {
    char tipo[TAM_TIPO]; /* RespReg */
    int aceite;
    char motivo[TAM_TEXTO];
} MsgRespRegisto;
typedef struct {
    char tipo[TAM_TIPO]; /* Aceita */
    char username[MAX_USERNAME + 1];
    int id;
} MsgAceita;
/* Entregue, Estado, Ganhos, Sai: sem parametros, mas com identidade. */
typedef struct {
    char tipo[TAM_TIPO];
    char username[MAX_USERNAME + 1];
} MsgComandoEstafeta;
typedef struct {
    char tipo[TAM_TIPO]; /* Anuncio */
    int id;
    char origem[MAX_LOCAL + 1], destino[MAX_LOCAL + 1];
    double peso, valor;
    int segundos_restantes;
} MsgAnuncio;
/* Resposta textual: resultado de aceita/entregue/estado/ganhos/sai.
 * A central formata o estado; o estafeta apenas o apresenta. */
typedef struct {
    char tipo[TAM_TIPO]; /* Resposta */
    int sucesso;
    char texto[TAM_TEXTO];
} MsgResposta;
typedef struct { char tipo[TAM_TIPO]; } MsgEncerra;

_Static_assert(sizeof(MsgPedido) == 62, "Protocolo pedido tem 62 bytes");

#endif
