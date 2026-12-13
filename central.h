#ifndef ENTREGA_CENTRAL_H
#define ENTREGA_CENTRAL_H
#include "config.h"
#include "mensagens.h"
#include <pthread.h>
#define TAM_FILA 128
#define TAM_RESPOSTAS 64
typedef enum { EV_CONSOLA, EV_PEDIDO, EV_REGISTO, EV_COMANDO,
               EV_DESLIGOU, EV_SINAL, EV_ERRO } TipoEvento;
typedef struct {
    TipoEvento tipo;
    int slot, sessao, numero;
    union { char linha[TAM_LINHA]; MsgPedidoGerador pedido;
            MsgRegisto registo; MsgComando comando; } dados;
} Evento;
typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t disponivel, espaco;
    Evento eventos[TAM_FILA];
    int inicio, quantidade, parar;
} Fila;
typedef struct {
    Fila *fila;
    int fd, slot, sessao;
} Leitor;
typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t disponivel;
    MsgResposta mensagens[TAM_RESPOSTAS];
    int inicio, quantidade, fd, slot, sessao;
    Fila *fila;
} Emissor;
typedef struct {
    int ativo, sessao, id_pedido;
    char username[MAX_USERNAME + 1];
    pid_t pid;
    unsigned long entregas;
    double ganhos;
    int fd_entrada, fd_saida;
    char entrada[TAM_CAMINHO], saida[TAM_CAMINHO];
    pthread_t thread, thread_envio;
    Leitor leitor;
    Emissor emissor;
} RegistoEstafeta;
typedef struct {
    ConfigCentral config;
    Estatisticas stats;
    Pedido pedidos[MAX_PEDIDOS];
    RegistoEstafeta estafetas[MAX_ESTAFETAS];
    Fila fila;
    pid_t tarifador;
    int envio, resposta, fifo, terminar, erro, proximo_id, sessao;
} Central;
#endif
