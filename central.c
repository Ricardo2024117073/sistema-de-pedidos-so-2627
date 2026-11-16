#include "central.h"
#include "comandos.h"
#include "mensagens.h"
#include "estafeta.h"
#include <errno.h>
#include <fcntl.h> /* open e O_CREAT/O_EXCL; nao se usa a funcao fcntl */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* Programa sequencial nesta meta: um pedido debug de cada vez.
 * Nao ha threads, polling, select ou FIFOs.
 * Os unicos globais sao os dados necessarios aos handlers de sinais. */
static volatile sig_atomic_t parar;
static volatile sig_atomic_t filho_terminou;
static volatile sig_atomic_t a_encerrar;
static volatile sig_atomic_t fd_envio = -1, fd_resposta = -1;

static void fechar_canal(volatile sig_atomic_t *fd) {
    int atual = *fd;
    *fd = -1;
    if (atual >= 0) close(atual);
}

static void sinal(int numero) {
    int anterior = errno;
    if (numero == SIGCHLD) filho_terminou = 1;
    if (!a_encerrar) {
        parar = 1;
        /* close e async-signal-safe. Evita a janela flag -> read:
         * mesmo se o sinal chegar antes de read, o descritor ja nao existe.
         * Nao abrimos novos descritores depois do arranque. */
        close(STDIN_FILENO);
        fechar_canal(&fd_envio);
        fechar_canal(&fd_resposta);
    }
    errno = anterior;
}

static int instalar_sinais(void) {
    struct sigaction sa = {0}, ign = {0};
    sa.sa_handler = sinal;
    sigemptyset(&sa.sa_mask);
    sigaddset(&sa.sa_mask, SIGINT);
    sigaddset(&sa.sa_mask, SIGTERM);
    sigaddset(&sa.sa_mask, SIGCHLD);
    sa.sa_flags = SA_NOCLDSTOP; /* filho suspenso nao e filho terminado */
    ign.sa_handler = SIG_IGN;
    sigemptyset(&ign.sa_mask);
    return sigaction(SIGINT, &sa, NULL) || sigaction(SIGTERM, &sa, NULL) ||
           sigaction(SIGCHLD, &sa, NULL) || sigaction(SIGPIPE, &ign, NULL);
}

/* 1=linha, 0=EOF, -1=erro/interrupcao, -2=linha longa/NUL.
 * Descarta o resto de uma linha invalida; nunca o executa como novo comando. */
static int ler_linha(int fd, char *linha, size_t tam) {
    size_t n = 0;
    int invalida = 0;
    char ch;
    while (!parar) {
        ssize_t r = read(fd, &ch, 1);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) {
            linha[n] = '\0';
            return invalida ? -2 : (n ? 1 : 0);
        }
        if (ch == '\n') {
            linha[n] = '\0';
            return invalida ? -2 : 1;
        }
        if (!ch || n + 1 >= tam) invalida = 1;
        if (!invalida) linha[n++] = ch;
    }
    return -1;
}

static int escrever_tudo(int fd, const char *texto, size_t n) {
    size_t pos = 0;
    while (pos < n && !parar) {
        ssize_t r = write(fd, texto + pos, n - pos);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return -1;
        pos += (size_t)r;
    }
    return pos == n ? 0 : -1;
}

static pid_t iniciar_tarifador(const ConfigCentral *cfg) {
    char caminho[TAM_CAMINHO + sizeof NOME_TARIFADOR + 1];
    int entrada[2], saida[2];
    pid_t pid;
    snprintf(caminho, sizeof caminho, "%s/%s", cfg->bindir, NOME_TARIFADOR);
    if (pipe(entrada) == -1) return -1;
    if (pipe(saida) == -1) {
        close(entrada[0]); close(entrada[1]); return -1;
    }
    /* Publicar os descritores usados pelo handler durante a execucao. */
    fd_envio = entrada[1];
    fd_resposta = saida[0];
    if (parar) {
        close(entrada[0]); close(saida[1]);
        fechar_canal(&fd_envio); fechar_canal(&fd_resposta);
        return -1;
    }
    pid = fork();
    if (pid == 0) {
        struct sigaction ign = {0}, normal = {0};
        ign.sa_handler = SIG_IGN;
        normal.sa_handler = SIG_DFL;
        sigemptyset(&ign.sa_mask); sigemptyset(&normal.sa_mask);
        /* Ctrl+C da consola e tratado pela central; o filho termina por EOF. */
        if (sigaction(SIGINT, &ign, NULL) || sigaction(SIGTERM, &normal, NULL) ||
            sigaction(SIGCHLD, &normal, NULL) || sigaction(SIGPIPE, &normal, NULL))
            _exit(126);
        close(entrada[1]); close(saida[0]);
        /* dup usa o menor descritor livre, aqui 0 e depois 1 (Ficha 3). */
        close(STDIN_FILENO);
        if (dup(entrada[0]) != STDIN_FILENO) _exit(126);
        close(STDOUT_FILENO);
        if (dup(saida[1]) != STDOUT_FILENO) _exit(126);
        close(entrada[0]); close(saida[1]);
        execl(caminho, NOME_TARIFADOR, (char *)NULL);
        perror("Falha ao executar tarifador");
        _exit(127);
    }
    close(entrada[0]); close(saida[1]);
    if (pid < 0) {
        fechar_canal(&fd_envio); fechar_canal(&fd_resposta);
    }
    return pid;
}

static int tarifar(const Comando *cmd) {
    char envio[TAM_LINHA], resposta[TAM_LINHA], *texto_distancia, *texto_valor;
    double distancia, valor;
    int n = snprintf(envio, sizeof envio, "%s %s %.17g\n", cmd->origem, cmd->destino, cmd->peso);
    if (n < 0 || n >= (int)sizeof envio ||
        escrever_tudo(fd_envio, envio, (size_t)n) ||
        ler_linha(fd_resposta, resposta, sizeof resposta) != 1) {
        fprintf(stderr, "Erro: comunicacao com tarifador interrompida.\n");
        return -1;
    }
    /* Exigir dois campos separados por espacos: sscanf("%lf %lf")
     * tambem aceitaria "1+2" como dois numeros. strtod permite ainda
     * detetar valores fora do intervalo representavel (ERANGE). */
    texto_distancia = strtok(resposta, " \t\r\n");
    texto_valor = strtok(NULL, " \t\r\n");
    if (!texto_distancia || !texto_valor || strtok(NULL, " \t\r\n"))
        goto resposta_invalida;
    if (real_nao_negativo(texto_distancia, &distancia) ||
        real_nao_negativo(texto_valor, &valor)) goto resposta_invalida;
    printf("Pedido tarifado: %s -> %s; peso=%.3f kg; distancia=%.3f km; valor=%.2f EUR\n",
           cmd->origem, cmd->destino, cmd->peso, distancia, valor);
    return 0;
resposta_invalida:
    fprintf(stderr, "Erro: resposta invalida do tarifador.\n");
    return -1;
}

static void mostrar_stats(const Estatisticas *s) {
    printf("Recebidos: %lu\nAtribuidos: %lu\nConcluidos: %lu\n"
           "Expirados: %lu\nPerdidos: %lu\nValor concluido: %.2f EUR\n",
           s->recebidos, s->atribuidos, s->concluidos, s->expirados,
           s->perdidos, s->valor_concluido);
}

int main(int argc, char **argv) {
    Central c = {0};
    char erro[TAM_LINHA], linha[TAM_LINHA];
    int marcador, resultado = EXIT_SUCCESS, estado = 0;
    pid_t esperado;
    setbuf(stdout, NULL);
    if (ler_config(argc, argv, &c.config, erro, sizeof erro)) {
        fprintf(stderr, "%s\n", erro); return EXIT_FAILURE;
    }
    /* Ativar antes de reservar recursos, para cobrir SIGINT no arranque. */
    if (instalar_sinais()) { perror("Instalar sinais"); return EXIT_FAILURE; }
    if (parar) return EXIT_SUCCESS;
    /* Marcador vazio: exclusao atomica, nao comunicacao nem persistencia.
     * NUNCA remover um marcador que esta instancia nao criou. */
    marcador = open(MARCADOR_CENTRAL, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (marcador == -1) {
        if (errno == EEXIST)
            fprintf(stderr, "Central ja em execucao ou marcador antigo: %s.\n", MARCADOR_CENTRAL);
        else perror("Criar marcador de instancia");
        return EXIT_FAILURE;
    }
    close(marcador); /* nenhum PID/dado escrito no ficheiro */
    c.pid_tarifador = iniciar_tarifador(&c.config);
    if (c.pid_tarifador < 0) {
        if (!parar) perror("Arranque do tarifador");
        resultado = EXIT_FAILURE;
    } else {
        printf("Meta 1: prazo=%d; max_estafetas=%d; BINDIR=%s\n",
               c.config.prazo_aceitacao, c.config.max_estafetas, c.config.bindir);
        printf("Processo filho criado: %ld (falhas de exec sao reportadas e terminam a central).\n",
               (long)c.pid_tarifador);
        while (!parar) {
            Comando cmd;
            int r;
            printf("central> ");
            r = ler_linha(STDIN_FILENO, linha, sizeof linha);
            if (r == 0) { printf("EOF: a encerrar.\n"); break; }
            if (r == -2) { printf("Erro: linha demasiado longa ou com NUL.\n"); continue; }
            if (r < 0) {
                if (!parar) { perror("Ler consola"); resultado = EXIT_FAILURE; }
                break;
            }
            if (analisar_comando(linha, &cmd, erro, sizeof erro)) {
                printf("Erro: %s\n", erro); continue;
            }
            if (cmd.tipo == CMD_ENCERRA) break;
            if (cmd.tipo == CMD_STATS) mostrar_stats(&c.stats);
            else if (cmd.tipo == CMD_PEDIDO) {
                /* Conta a chegada valida, nao a conclusao da entrega. */
                ++c.stats.recebidos;
                if (tarifar(&cmd)) { resultado = EXIT_FAILURE; break; }
            } else if (cmd.tipo != CMD_VAZIO)
                printf("Sintaxe valida; funcionalidade reservada a meta final.\n");
        }
    }
    if (filho_terminou) {
        fprintf(stderr, "Erro: tarifador terminou inesperadamente (inclui falha de exec).\n");
        resultado = EXIT_FAILURE;
    }
    a_encerrar = 1;
    fechar_canal(&fd_envio); /* EOF no stdin do tarifador */
    fechar_canal(&fd_resposta);
    if (c.pid_tarifador > 0) {
        /* So existe um filho nesta meta: wait recolhe o tarifador,
         * como no exemplo traduz.c das aulas. */
        do { esperado = wait(&estado); }
        while (esperado < 0 && errno == EINTR);
        if (esperado < 0) { perror("wait"); resultado = EXIT_FAILURE; }
        else if (!parar && (!WIFEXITED(estado) || WEXITSTATUS(estado) != 0)) {
            fprintf(stderr, "Tarifador terminou com erro.\n"); resultado = EXIT_FAILURE;
        }
    }
    if (unlink(MARCADOR_CENTRAL) == -1) { perror("Remover marcador"); resultado = EXIT_FAILURE; }
    printf("Central encerrada; recursos libertados.\n");
    return resultado;
}
