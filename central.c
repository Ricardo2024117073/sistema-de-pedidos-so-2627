#include "central.h"
#include "comandos.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* Funcoes auxiliares locais de leitura, escrita e validacao. */
static int ler_exato(int fd, void *dados, size_t n) {
    size_t pos = 0;
    while (pos < n) {
        ssize_t r = read(fd, (char *)dados + pos, n - pos);
        if (r < 0 && errno == EINTR) continue;
        if (r < 0) return -1;
        if (!r) return pos ? -1 : 0;
        pos += (size_t)r;
    }
    return 1;
}

static int enviar_mensagem(int fd, const void *dados, size_t n) {
    ssize_t r;
    do { r = write(fd, dados, n); } while (r < 0 && errno == EINTR);
    return r == (ssize_t)n ? 0 : -1;
}

static int ler_linha(int fd, char *linha, size_t tam) {
    size_t pos = 0;
    int invalida = 0;
    for (;;) {
        char ch;
        ssize_t r = read(fd, &ch, 1);
        if (r < 0 && errno == EINTR) continue;
        if (r < 0) return -1;
        if (!r || ch == '\n') {
            linha[pos] = '\0';
            return invalida ? -2 : ((!r && !pos) ? 0 : 1);
        }
        if (!ch || pos + 1 >= tam) invalida = 1;
        if (!invalida) linha[pos++] = ch;
    }
}

static int texto_valido(const char *texto, size_t tam) {
    return memchr(texto, '\0', tam) != NULL;
}

static int nome_valido(const char *nome) {
    size_t n = strlen(nome);
    if (!n || n > MAX_USERNAME) return 0;
    for (size_t i = 0; i < n; i++)
        if (!((nome[i] >= 'a' && nome[i] <= 'z') ||
              (nome[i] >= 'A' && nome[i] <= 'Z') ||
              (nome[i] >= '0' && nome[i] <= '9') ||
              nome[i] == '_' || nome[i] == '-')) return 0;
    return 1;
}


/* Os leitores so produzem eventos. Apenas a thread principal altera pedidos,
 * registos, ganhos e estatisticas, pela ordem de entrada na fila. */
static void desbloquear(void *arg) { pthread_mutex_unlock(arg); }
static int colocar(Fila *f, const Evento *e) {
    int aceite;
    pthread_mutex_lock(&f->mutex);
    pthread_cleanup_push(desbloquear, &f->mutex);
    while (f->quantidade == TAM_FILA && !f->parar)
        pthread_cond_wait(&f->espaco, &f->mutex);
    aceite = !f->parar;
    if (aceite) {
        f->eventos[(f->inicio + f->quantidade) % TAM_FILA] = *e;
        f->quantidade++;
        pthread_cond_signal(&f->disponivel);
    }
    pthread_cleanup_pop(1);
    return aceite;
}

/* Espera por um evento ou pelo proximo prazo, sem sondagem periodica. */
static int retirar(Fila *f, Evento *e, time_t limite) {
    int r = 0;
    pthread_mutex_lock(&f->mutex);
    while (!f->quantidade && !f->parar) {
        if (limite) {
            struct timespec ts = {limite, 0};
            r = pthread_cond_timedwait(&f->disponivel, &f->mutex, &ts);
        } else r = pthread_cond_wait(&f->disponivel, &f->mutex);
        if (r) break;
    }
    if (f->quantidade) {
        *e = f->eventos[f->inicio];
        f->inicio = (f->inicio + 1) % TAM_FILA;
        f->quantidade--;
        pthread_cond_signal(&f->espaco);
        r = 1;
    } else r = (r == 0 || r == ETIMEDOUT) ? 0 : -1;
    pthread_mutex_unlock(&f->mutex);
    return r;
}

static void *ler_consola(void *arg) {
    Fila *f = arg;
    for (;;) {
        Evento e = {.tipo = EV_CONSOLA};
        int r = ler_linha(STDIN_FILENO, e.dados.linha, sizeof e.dados.linha);
        if (!r) strcpy(e.dados.linha, "encerra");
        if (r == -2) strcpy(e.dados.linha, "erro_linha_invalida");
        if (r == -1) e.tipo = EV_ERRO;
        if (!colocar(f, &e) || (r <= 0 && r != -2)) break;
    }
    return NULL;
}

static void *ler_principal(void *arg) {
    Leitor *l = arg;
    for (;;) {
        char tipo[12];
        Evento e = {0};
        int r = ler_exato(l->fd, tipo, sizeof tipo);
        if (r != 1 || !texto_valido(tipo, sizeof tipo)) break;
        if (!strcmp(tipo, "pedido")) {
            e.tipo = EV_PEDIDO;
            memcpy(e.dados.pedido.tipo, tipo, sizeof tipo);
            r = ler_exato(l->fd, e.dados.pedido.corpo, 50);
        } else if (!strcmp(tipo, "RegistoEst")) {
            e.tipo = EV_REGISTO;
            memcpy(e.dados.registo.tipo, tipo, sizeof tipo);
            r = ler_exato(l->fd, (char *)&e.dados.registo + sizeof tipo,
                          sizeof(MsgRegisto) - sizeof tipo);
        } else break; /* Tipo desconhecido: nao adivinhar o tamanho do corpo. */
        if (r != 1 || !colocar(l->fila, &e)) break;
    }
    Evento erro = {.tipo = EV_ERRO};
    colocar(l->fila, &erro);
    return NULL;
}

static void *ler_estafeta(void *arg) {
    Leitor *l = arg;
    for (;;) {
        Evento e = {.tipo = EV_COMANDO, .slot = l->slot, .sessao = l->sessao};
        if (ler_exato(l->fd, &e.dados.comando, sizeof(MsgComando)) != 1) break;
        if (!colocar(l->fila, &e)) return NULL;
    }
    Evento e = {.tipo = EV_DESLIGOU, .slot = l->slot, .sessao = l->sessao};
    colocar(l->fila, &e);
    return NULL;
}

/* Um pipe cheio suspende apenas este emissor, nunca a central inteira.
 * A fila comporta todos os anuncios pendentes e respostas de controlo. */
static void *enviar_estafeta(void *arg) {
    Emissor *s = arg;
    for (;;) {
        MsgResposta m;
        pthread_mutex_lock(&s->mutex);
        pthread_cleanup_push(desbloquear, &s->mutex);
        while (!s->quantidade) pthread_cond_wait(&s->disponivel, &s->mutex);
        m = s->mensagens[s->inicio];
        s->inicio = (s->inicio + 1) % TAM_RESPOSTAS;
        s->quantidade--;
        pthread_cleanup_pop(1);
        if (enviar_mensagem(s->fd, &m, sizeof m)) break;
    }
    Evento e = {.tipo=EV_DESLIGOU, .slot=s->slot, .sessao=s->sessao};
    colocar(s->fila, &e);
    return NULL;
}

static int enfileirar_resposta(Emissor *s, const char *texto) {
    int r = -1;
    pthread_mutex_lock(&s->mutex);
    if (s->quantidade < TAM_RESPOSTAS) {
        MsgResposta *m = &s->mensagens[(s->inicio+s->quantidade)%TAM_RESPOSTAS];
        memset(m, 0, sizeof *m);
        strcpy(m->tipo, "Resposta");
        snprintf(m->texto, sizeof m->texto, "%s", texto);
        s->quantidade++;
        pthread_cond_signal(&s->disponivel);
        r = 0;
    }
    pthread_mutex_unlock(&s->mutex);
    return r;
}

typedef struct { Fila *fila; sigset_t sinais; pid_t filho; } LeitorSinais;
static void *ler_sinais(void *arg) {
    LeitorSinais *s = arg;
    for (;;) {
        Evento e = {.tipo = EV_SINAL};
        if (sigwait(&s->sinais, &e.numero)) break;
        /* Interrompe tambem uma eventual leitura da resposta do tarifador. */
        if (e.numero == SIGINT || e.numero == SIGTERM) kill(s->filho, SIGTERM);
        if (!colocar(s->fila, &e)) break;
    }
    return NULL;
}

static int abrir_tarifador(Central *c) {
    int entrada[2], saida[2];
    char caminho[TAM_CAMINHO + 32];
    snprintf(caminho, sizeof caminho, "%s/%s", c->config.bindir, NOME_TARIFADOR);
    if (pipe(entrada)) return -1;
    if (pipe(saida)) { close(entrada[0]); close(entrada[1]); return -1; }
    c->tarifador = fork();
    if (c->tarifador == 0) {
        sigset_t vazia;
        sigemptyset(&vazia);
        sigprocmask(SIG_SETMASK, &vazia, NULL);
        signal(SIGINT, SIG_IGN);
        signal(SIGPIPE, SIG_DFL);
        close(entrada[1]); close(saida[0]);
        close(STDIN_FILENO);
        if (dup(entrada[0]) != STDIN_FILENO) _exit(126);
        close(STDOUT_FILENO);
        if (dup(saida[1]) != STDOUT_FILENO) _exit(126);
        close(entrada[0]); close(saida[1]);
        execl(caminho, NOME_TARIFADOR, (char *)NULL);
        perror("Executar tarifador");
        _exit(127);
    }
    close(entrada[0]); close(saida[1]);
    if (c->tarifador < 0) { close(entrada[1]); close(saida[0]); return -1; }
    c->envio = entrada[1]; c->resposta = saida[0];
    return 0;
}

static int tarifar(Central *c, Pedido *p) {
    char texto[TAM_LINHA], *a, *b;
    int n = snprintf(texto, sizeof texto, "%s %s %.17g\n", p->origem, p->destino, p->peso);
    if (n < 0 || (size_t)n >= sizeof texto || enviar_mensagem(c->envio, texto, (size_t)n) ||
        ler_linha(c->resposta, texto, sizeof texto) != 1) return -1;
    a = strtok(texto, " \t\r\n"); b = strtok(NULL, " \t\r\n");
    if (!a || !b || strtok(NULL, " \t\r\n") ||
        real_nao_negativo(a, &p->distancia) || real_nao_negativo(b, &p->valor)) return -1;
    return 0;
}

static int procurar(Central *c, int id) {
    for (int i = 0; i < MAX_PEDIDOS; i++)
        if (c->pedidos[i].ativo && c->pedidos[i].id == id) return i;
    return -1;
}
static int responder_fd(int fd, const char *tipo, const char *texto) {
    MsgResposta m = {0};
    snprintf(m.tipo, sizeof m.tipo, "%s", tipo);
    snprintf(m.texto, sizeof m.texto, "%s", texto);
    return enviar_mensagem(fd, &m, sizeof m);
}
static void desligar(Central *c, int i, int voluntario);
static void anunciar(Central *c, const Pedido *p);
static int responder(Central *c, int i, const char *texto) {
    if (!enfileirar_resposta(&c->estafetas[i].emissor, texto)) return 0;
    printf("Estafeta %s nao acompanha as respostas: canal encerrado.\n",c->estafetas[i].username);
    desligar(c, i, 0);
    return -1;
}
static void desligar(Central *c, int i, int voluntario) {
    RegistoEstafeta *e = &c->estafetas[i];
    if (!e->ativo) return;
    int pi = procurar(c, e->id_pedido);
    e->ativo = 0;
    pthread_cancel(e->thread);
    pthread_join(e->thread, NULL);
    pthread_cancel(e->thread_envio);
    pthread_join(e->thread_envio, NULL);
    close(e->emissor.fd);
    pthread_cond_destroy(&e->emissor.disponivel);
    pthread_mutex_destroy(&e->emissor.mutex);
    close(e->fd_entrada); close(e->fd_saida);
    unlink(e->entrada); unlink(e->saida);
    printf("Estafeta %s %s.\n", e->username, voluntario ? "saiu" : "desapareceu/desligou");
    if (pi >= 0 && c->pedidos[pi].estado == PEDIDO_EM_CURSO) {
        Pedido *p = &c->pedidos[pi];
        if (voluntario && !c->terminar) {
            /* Nao descartar uma entrega devolvida: o array comporta os 50
             * pedidos existentes; novas chegadas ficam limitadas a 30. */
            p->estado = PEDIDO_POR_ATRIBUIR; p->indice_estafeta = -1;
            p->limite_aceitacao = time(NULL) + p->segundos_restantes;
            printf("Pedido #%d voltou a ficar disponivel (%ds).\n", p->id, p->segundos_restantes);
            anunciar(c, p);
        } else {
            p->ativo = 0; p->estado = PEDIDO_PERDIDO; c->stats.perdidos++;
            printf("Pedido #%d perdido.\n", p->id);
        }
    }
}
static void anunciar_um(Central *c, int i, const Pedido *p) {
    char texto[TAM_LINHA];
    long falta = (long)(p->limite_aceitacao - time(NULL));
    if (falta <= 0) return;
    snprintf(texto, sizeof texto, "Pedido #%d disponivel: %s -> %s; %.3f kg; %.2f EUR; prazo %lds.",
             p->id, p->origem, p->destino, p->peso, p->valor, falta);
    responder(c, i, texto);
}
static void anunciar(Central *c, const Pedido *p) {
    printf("Pedido #%d anunciado aos estafetas livres.\n", p->id);
    for (int i = 0; i < c->config.max_estafetas; i++)
        if (c->estafetas[i].ativo && !c->estafetas[i].id_pedido) anunciar_um(c, i, p);
}
static void pendentes_para(Central *c, int i) {
    for (int j = 0; j < MAX_PEDIDOS && c->estafetas[i].ativo; j++)
        if (c->pedidos[j].ativo && c->pedidos[j].estado == PEDIDO_POR_ATRIBUIR)
            anunciar_um(c, i, &c->pedidos[j]);
}

static void novo_pedido(Central *c, int id, const char *origem, const char *destino, double peso) {
    int slot = -1, pendentes = 0;
    c->stats.recebidos++;
    for (int i = 0; i < MAX_PEDIDOS; i++) {
        if (!c->pedidos[i].ativo) slot = i;
        else if (c->pedidos[i].estado == PEDIDO_POR_ATRIBUIR) pendentes++;
    }
    if (pendentes >= MAX_PENDENTES || slot < 0) { puts("Pedido descartado: limite de pedidos atingido."); return; }
    if (id > 0 && procurar(c, id) >= 0) { puts("Pedido descartado: ID repetido."); return; }
    if (!id) {
        /* IDs de teste descem a partir do limite, evitando os IDs normais dos
         * geradores. Mesmo assim verifica-se qualquer colisao ativa. */
        while (c->proximo_id > 0 && procurar(c, c->proximo_id) >= 0) c->proximo_id--;
        if (!c->proximo_id) { puts("IDs de teste esgotados."); return; }
        id = c->proximo_id--;
    }
    Pedido p = {0};
    p.id = id; p.peso = peso;
    strcpy(p.origem, origem); strcpy(p.destino, destino);
    if (tarifar(c, &p)) { puts("Erro de comunicacao com tarifador."); c->erro = c->terminar = 1; return; }
    p.ativo = 1; p.estado = PEDIDO_POR_ATRIBUIR; p.indice_estafeta = -1;
    p.segundos_restantes = c->config.prazo_aceitacao;
    p.limite_aceitacao = time(NULL) + c->config.prazo_aceitacao;
    c->pedidos[slot] = p;
    printf("Pedido #%d tarifado: %s -> %s; %.3f kg; %.3f km; %.2f EUR.\n", id, origem, destino, peso, p.distancia, p.valor);
    anunciar(c, &c->pedidos[slot]);
}

static void pedido_gerador(Central *c, const MsgPedidoGerador *m) {
    char copia[50], *v[5]; int n = 0, id; double peso;
    if (!texto_valido(m->corpo, sizeof m->corpo)) { puts("Pedido invalido: sem terminador."); return; }
    strcpy(copia, m->corpo);
    for (char *p = strtok(copia, " \t\r\n"); p && n < 5; p = strtok(NULL, " \t\r\n")) v[n++] = p;
    if (n != 4 || inteiro_positivo(v[0], MAX_INTEIRO, &id) ||
        strlen(v[1]) > MAX_LOCAL || strlen(v[2]) > MAX_LOCAL ||
        real_nao_negativo(v[3], &peso) || peso <= 0) { puts("Pedido invalido do gerador."); return; }
    novo_pedido(c, id, v[1], v[2], peso);
}

static int fifo_valido(const char *p) {
    struct stat s;
    return lstat(p, &s) == 0 && S_ISFIFO(s.st_mode) && s.st_uid == getuid();
}
static void registar(Central *c, const MsgRegisto *r) {
    int slot = -1, repetido = 0;
    char entrada[TAM_CAMINHO], saida[TAM_CAMINHO];
    if (!texto_valido(r->username, sizeof r->username) || !nome_valido(r->username) || r->pid <= 0 ||
        !texto_valido(r->entrada, sizeof r->entrada) || !texto_valido(r->saida, sizeof r->saida)) return;
    snprintf(entrada, sizeof entrada, "/tmp/est_in_%s_%ld.fifo", r->username, (long)r->pid);
    snprintf(saida, sizeof saida, "/tmp/est_out_%s_%ld.fifo", r->username, (long)r->pid);
    if (strcmp(entrada, r->entrada) || strcmp(saida, r->saida) || !fifo_valido(entrada) || !fifo_valido(saida)) return;
    int fd = open(entrada, O_WRONLY | O_NONBLOCK);
    if (fd < 0) return;
    for (int i = 0; i < c->config.max_estafetas; i++) {
        if (!c->estafetas[i].ativo && slot < 0) slot = i;
        if (c->estafetas[i].ativo && !strcmp(c->estafetas[i].username, r->username)) repetido = 1;
    }
    if (repetido || slot < 0) {
        responder_fd(fd, "ErroReg", repetido ? "Username ja ligado." : "Limite de estafetas atingido.");
        close(fd); return;
    }
    /* O estafeta abre o canal de envio antes de enviar o registo. */
    int leitura = open(saida, O_RDONLY | O_NONBLOCK);
    if (leitura < 0 || fcntl(leitura, F_SETFL, 0) < 0) {
        responder_fd(fd, "ErroReg", "Falha ao abrir canal.");
        if (leitura >= 0) close(leitura);
        close(fd); return;
    }
    RegistoEstafeta *e = &c->estafetas[slot];
    memset(e, 0, sizeof *e);
    e->sessao = ++c->sessao; e->pid = r->pid;
    strcpy(e->username, r->username); strcpy(e->entrada, entrada); strcpy(e->saida, saida);
    e->fd_entrada = fd; e->fd_saida = leitura;
    e->leitor = (Leitor){&c->fila, leitura, slot, e->sessao};
    /* Outra abertura, nao dup: o descritor de controlo continua nao bloqueante. */
    int escrita = open(entrada, O_WRONLY | O_NONBLOCK);
    if (escrita < 0 || fcntl(escrita, F_SETFL, 0) < 0) {
        responder_fd(fd,"ErroReg","Falha ao criar emissor.");
        if(escrita>=0) close(escrita);
        close(fd); close(leitura); return;
    }
    e->emissor.fd=escrita; e->emissor.slot=slot; e->emissor.sessao=e->sessao;
    e->emissor.fila=&c->fila;
    if(pthread_mutex_init(&e->emissor.mutex,NULL)) {
        responder_fd(fd,"ErroReg","Falha no mutex do emissor.");
        close(escrita); close(fd); close(leitura); return;
    }
    if(pthread_cond_init(&e->emissor.disponivel,NULL)) {
        responder_fd(fd,"ErroReg","Falha na condicao do emissor.");
        pthread_mutex_destroy(&e->emissor.mutex);
        close(escrita); close(fd); close(leitura); return;
    }
    if(pthread_create(&e->thread_envio,NULL,enviar_estafeta,&e->emissor)) {
        responder_fd(fd,"ErroReg","Falha ao criar emissor.");
        pthread_cond_destroy(&e->emissor.disponivel); pthread_mutex_destroy(&e->emissor.mutex);
        close(escrita); close(fd); close(leitura); return;
    }
    if (pthread_create(&e->thread, NULL, ler_estafeta, &e->leitor)) {
        responder_fd(fd, "ErroReg", "Falha ao criar leitor.");
        pthread_cancel(e->thread_envio); pthread_join(e->thread_envio,NULL);
        pthread_cond_destroy(&e->emissor.disponivel); pthread_mutex_destroy(&e->emissor.mutex);
        close(escrita); close(fd); close(leitura); return;
    }
    e->ativo = 1;
    if (responder_fd(fd, "RegOK", "Registo aceite.")) { desligar(c, slot, 0); return; }
    printf("Estafeta %s registado.\n", e->username);
    pendentes_para(c, slot);
}

static void comando_estafeta(Central *c, int i, MsgComando *m) {
    RegistoEstafeta *e = &c->estafetas[i];
    char resposta[TAM_LINHA], *v[3]; int n = 0;
    if (!texto_valido(m->tipo, sizeof m->tipo) || strcmp(m->tipo, "Comando") ||
        !texto_valido(m->username, sizeof m->username) || strcmp(m->username, e->username) ||
        !texto_valido(m->texto, sizeof m->texto)) { desligar(c, i, 0); return; }
    for (char *p = strtok(m->texto, " \t\r\n"); p && n < 3; p = strtok(NULL, " \t\r\n")) v[n++] = p;
    if (!n) return;
    if (!strcmp(v[0], "aceita") && n == 2) {
        char *fim; errno = 0; long id = strtol(v[1], &fim, 10);
        if (errno || *fim || id <= 0 || id > MAX_INTEIRO) {
            responder(c, i, "Erro: ID invalido."); return;
        }
        int pi = procurar(c, (int)id);
        if (e->id_pedido) { responder(c, i, "Erro: ja tem uma entrega em curso."); return; }
        if (pi < 0) { responder(c, i, "Erro: pedido inexistente ou expirado."); return; }
        Pedido *p = &c->pedidos[pi];
        if (p->estado != PEDIDO_POR_ATRIBUIR) { responder(c, i, "Erro: pedido ja atribuido."); return; }
        time_t agora = time(NULL);
        if (agora >= p->limite_aceitacao) {
            p->ativo = 0; p->estado = PEDIDO_EXPIRADO; c->stats.expirados++;
            responder(c, i, "Erro: pedido expirado."); return;
        }
        snprintf(resposta, sizeof resposta, "Pedido #%d atribuido a si: %s -> %s; %.3f kg; %.2f EUR.",
                 p->id, p->origem, p->destino, p->peso, p->valor);
        /* Reserva atomica na central apos conseguir enfileirar a confirmacao.
         * Se o envio falhar depois, EV_DESLIGOU da o pedido como perdido. */
        if (responder(c, i, resposta)) return;
        p->estado = PEDIDO_EM_CURSO; p->indice_estafeta = i;
        p->segundos_restantes = (int)(p->limite_aceitacao - agora);
        e->id_pedido = p->id; c->stats.atribuidos++;
        printf("Pedido #%d atribuido a %s.\n", p->id, e->username);
    } else if (!strcmp(v[0], "sai") && n == 1) {
        responder_fd(e->fd_entrada, "Encerra", "Saida aceite.");
        desligar(c, i, 1);
    } else if (!strcmp(v[0], "entregue") && n == 1) {
        int pi = procurar(c, e->id_pedido);
        if (pi < 0) { responder(c, i, "Erro: nao tem entrega em curso."); return; }
        Pedido *p = &c->pedidos[pi];
        p->estado = PEDIDO_CONCLUIDO; p->ativo = 0;
        e->entregas++; e->ganhos += p->valor; e->id_pedido = 0;
        c->stats.concluidos++; c->stats.valor_concluido += p->valor;
        snprintf(resposta, sizeof resposta, "Entrega #%d concluida; %.2f EUR. Total: %.2f EUR.", p->id, p->valor, e->ganhos);
        printf("Entrega #%d concluida por %s.\n", p->id, e->username);
        if (!responder(c, i, resposta)) pendentes_para(c, i);
    } else if (!strcmp(v[0], "ganhos") && n == 1) {
        snprintf(resposta, sizeof resposta, "Entregas: %lu; ganhos: %.2f EUR.", e->entregas, e->ganhos);
        responder(c, i, resposta);
    } else if (!strcmp(v[0], "estado") && n == 1) {
        int pi = procurar(c, e->id_pedido);
        if (pi < 0) strcpy(resposta, "Estado: LIVRE.");
        else {
            Pedido *p = &c->pedidos[pi];
            snprintf(resposta, sizeof resposta, "Estado: OCUPADO; pedido #%d: %s -> %s; %.3f kg; %.3f km; %.2f EUR.",
                     p->id, p->origem, p->destino, p->peso, p->distancia, p->valor);
        }
        responder(c, i, resposta);
    } else responder(c, i, "Erro: use aceita <id>, entregue, estado, ganhos ou sai, sem parametros extra.");
}

static time_t prazos(Central *c) {
    time_t agora = time(NULL), proximo = 0;
    for (int i = 0; i < MAX_PEDIDOS; i++) {
        Pedido *p = &c->pedidos[i];
        if (!p->ativo || p->estado != PEDIDO_POR_ATRIBUIR) continue;
        if (agora >= p->limite_aceitacao) {
            p->ativo = 0; p->estado = PEDIDO_EXPIRADO; c->stats.expirados++;
            printf("Pedido #%d expirou.\n", p->id);
        } else if (!proximo || p->limite_aceitacao < proximo) proximo = p->limite_aceitacao;
    }
    return proximo;
}
static void consola(Central *c, const char *linha) {
    Comando cmd; char erro[TAM_LINHA];
    if (analisar_comando(linha, &cmd, erro, sizeof erro)) { printf("Erro: %s\n", erro); return; }
    if (cmd.tipo == CMD_ENCERRA) c->terminar = 1;
    else if (cmd.tipo == CMD_PEDIDO) novo_pedido(c, 0, cmd.origem, cmd.destino, cmd.peso);
    else if (cmd.tipo == CMD_PRAZO) { c->config.prazo_aceitacao = cmd.prazo; printf("Prazo: %ds para novos pedidos.\n", cmd.prazo); }
    else if (cmd.tipo == CMD_STATS) {
        Estatisticas *s = &c->stats;
        printf("Recebidos: %lu\nAtribuidos: %lu\nConcluidos: %lu\nExpirados: %lu\nPerdidos: %lu\nValor concluido: %.2f EUR\n",
               s->recebidos,s->atribuidos,s->concluidos,s->expirados,s->perdidos,s->valor_concluido);
    } else if (cmd.tipo == CMD_ESTAFETAS) {
        int n = 0;
        for (int i = 0; i < c->config.max_estafetas; i++) if (c->estafetas[i].ativo) {
            RegistoEstafeta *e = &c->estafetas[i]; n++;
            printf("%s: %s; pedido=%d; entregas=%lu; ganhos=%.2f EUR\n", e->username,
                   e->id_pedido ? "OCUPADO" : "LIVRE",e->id_pedido,e->entregas,e->ganhos);
        }
        if (!n) puts("Sem estafetas ligados.");
    } else if (cmd.tipo == CMD_PEDIDOS) {
        int n = 0;
        for (int i = 0; i < MAX_PEDIDOS; i++) if (c->pedidos[i].ativo) {
            Pedido *p = &c->pedidos[i]; n++;
            printf("#%d: %s -> %s; %.3f kg; %.2f EUR; ",p->id,p->origem,p->destino,p->peso,p->valor);
            if (p->estado == PEDIDO_POR_ATRIBUIR) printf("POR_ATRIBUIR; faltam %lds\n",(long)(p->limite_aceitacao-time(NULL)));
            else printf("EM_CURSO; estafeta=%s\n",c->estafetas[p->indice_estafeta].username);
        }
        if (!n) puts("Sem pedidos ativos.");
    }
}

int main(int argc, char **argv) {
    Central c = {0}; char erro[TAM_LINHA];
    pthread_t console, principal, sinais;
    int tem_console = 0, tem_principal = 0, tem_sinais = 0, criou_fifo = 0;
    c.envio = c.resposta = c.fifo = -1;
    c.proximo_id = MAX_INTEIRO;
    setbuf(stdout, NULL);
    if (ler_config(argc, argv, &c.config, erro, sizeof erro)) { fprintf(stderr,"%s\n",erro); return 1; }
    signal(SIGPIPE, SIG_IGN);
    LeitorSinais ls = {.fila = &c.fila};
    sigemptyset(&ls.sinais); sigaddset(&ls.sinais,SIGINT); sigaddset(&ls.sinais,SIGTERM); sigaddset(&ls.sinais,SIGCHLD);
    if (pthread_sigmask(SIG_BLOCK,&ls.sinais,NULL)) return 1;
    int marcador = open(MARCADOR_CENTRAL,O_WRONLY|O_CREAT|O_EXCL,0600);
    if (marcador < 0) { perror("Central ja ativa ou marcador existente"); return 1; }
    close(marcador);
    /* Nao apagar um caminho preexistente: pode pertencer a outro recurso. */
    if (abrir_tarifador(&c)) { perror("Tarifador"); unlink(MARCADOR_CENTRAL); return 1; }
    pthread_mutex_init(&c.fila.mutex,NULL);
    pthread_cond_init(&c.fila.disponivel,NULL); pthread_cond_init(&c.fila.espaco,NULL);
    Leitor lf = {.fila=&c.fila}; ls.filho=c.tarifador;
    if (mkfifo(c.config.central_pipe,0600)) { perror("Criar CENTRAL_PIPE"); c.erro=1; goto fim; }
    criou_fifo=1;
    c.fifo=open(c.config.central_pipe,O_RDWR);
    if (c.fifo < 0) { perror("Abrir CENTRAL_PIPE"); c.erro=1; goto fim; }
    lf.fd=c.fifo;
    if (pthread_create(&sinais,NULL,ler_sinais,&ls)) { c.erro=1; goto fim; } tem_sinais=1;
    if (pthread_create(&principal,NULL,ler_principal,&lf)) { c.erro=1; goto fim; } tem_principal=1;
    if (pthread_create(&console,NULL,ler_consola,&c.fila)) { c.erro=1; goto fim; } tem_console=1;
    printf("Central ativa: prazo=%d; max_estafetas=%d; PIPE=%s\ncentral> ",c.config.prazo_aceitacao,c.config.max_estafetas,c.config.central_pipe);
    while (!c.terminar) {
        Evento e;
        int r=retirar(&c.fila,&e,prazos(&c));
        if (r < 0) { c.erro=1; break; }
        if (!r) continue;
        prazos(&c);
        if (e.tipo==EV_CONSOLA) { consola(&c,e.dados.linha); if(!c.terminar) printf("central> "); }
        else if(e.tipo==EV_PEDIDO) pedido_gerador(&c,&e.dados.pedido);
        else if(e.tipo==EV_REGISTO) registar(&c,&e.dados.registo);
        else if(e.tipo==EV_SINAL) { if(e.numero==SIGCHLD) { puts("Tarifador terminou inesperadamente."); c.erro=1; } c.terminar=1; }
        else if(e.tipo==EV_ERRO) { puts("Erro na leitura da consola/protocolo FIFO."); c.erro=c.terminar=1; }
        else if(e.slot>=0 && e.slot<c.config.max_estafetas && c.estafetas[e.slot].ativo && c.estafetas[e.slot].sessao==e.sessao) {
            if(e.tipo==EV_DESLIGOU) desligar(&c,e.slot,0);
            else comando_estafeta(&c,e.slot,&e.dados.comando);
        }
    }
fim:
    c.terminar=1;
    pthread_mutex_lock(&c.fila.mutex); c.fila.parar=1;
    pthread_cond_broadcast(&c.fila.espaco); pthread_mutex_unlock(&c.fila.mutex);
    if(tem_console) { pthread_cancel(console); pthread_join(console,NULL); }
    if(tem_principal) { pthread_cancel(principal); pthread_join(principal,NULL); }
    if(tem_sinais) { pthread_cancel(sinais); pthread_join(sinais,NULL); }
    for(int i=0;i<c.config.max_estafetas;i++) if(c.estafetas[i].ativo) {
        responder_fd(c.estafetas[i].fd_entrada,"Encerra","Central a encerrar."); desligar(&c,i,0);
    }
    if(c.fifo>=0) close(c.fifo);
    if(criou_fifo) unlink(c.config.central_pipe);
    close(c.envio); close(c.resposta);
    int estado; pid_t p;
    do { p=wait(&estado); } while(p<0 && errno==EINTR);
    if(p<0) c.erro=1;
    unlink(MARCADOR_CENTRAL);
    pthread_cond_destroy(&c.fila.disponivel); pthread_cond_destroy(&c.fila.espaco); pthread_mutex_destroy(&c.fila.mutex);
    puts("Central encerrada; recursos libertados.");
    return c.erro ? EXIT_FAILURE : EXIT_SUCCESS;
}
