#ifndef ENTREGA_MENSAGENS_H
#define ENTREGA_MENSAGENS_H
#include "comum.h"

/* FIFO principal: o tipo determina quantos bytes faltam ler.
 * Cada emissor escreve uma mensagem completa numa unica chamada write. */
typedef struct { char tipo[12]; char corpo[50]; } MsgPedidoGerador;
typedef struct {
    char tipo[12]; /* RegistoEst */
    char username[MAX_USERNAME + 1];
    pid_t pid;
    char entrada[TAM_CAMINHO]; /* central -> estafeta */
    char saida[TAM_CAMINHO];   /* estafeta -> central */
} MsgRegisto;
typedef struct {
    char tipo[12]; /* Comando */
    char username[MAX_USERNAME + 1];
    char texto[TAM_LINHA];
} MsgComando;
typedef struct {
    char tipo[12]; /* RegOK, ErroReg, Resposta, Encerra */
    char texto[TAM_LINHA];
} MsgResposta;
_Static_assert(sizeof(MsgPedidoGerador) == 62, "Pedido oficial: 62 bytes");
/* Linux garante escritas atomicas de ate 4096 bytes num pipe. */
_Static_assert(sizeof(MsgRegisto) <= 4096, "Registo demasiado grande");
_Static_assert(sizeof(MsgComando) <= 4096, "Comando demasiado grande");
_Static_assert(sizeof(MsgResposta) <= 4096, "Resposta demasiado grande");
#endif
