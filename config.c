#include "config.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


int real_nao_negativo(const char *texto, double *resultado) {
    char *fim;
    double n;
    if (!texto || !*texto) return -1;
    /* Apenas caracteres de numeros decimais. Assim, nan/inf nao chegam
     * a conversao. strtod verifica a sintaxe e ERANGE deteta overflow. */
    for (const char *p = texto; *p; ++p)
        if ((*p < '0' || *p > '9') && *p != '.' && *p != '+' &&
            *p != '-' && *p != 'e' && *p != 'E') return -1;
    errno = 0;
    n = strtod(texto, &fim);
    if (errno == ERANGE || fim == texto || *fim || n < 0) return -1;
    *resultado = n;
    return 0;
}

int inteiro_positivo(const char *texto, int maximo, int *resultado) {
    char *fim;
    long n;
    if (texto == NULL || *texto == '\0') return -1;
    /* Nao aceitar sinais, decimais, sufixos ou espacos escondidos. */
    for (const char *p = texto; *p; ++p)
        if (*p < '0' || *p > '9') return -1;
    errno = 0;
    n = strtol(texto, &fim, 10);
    if (errno == ERANGE || *fim || n < 1 || n > maximo) return -1;
    *resultado = (int)n;
    return 0;
}

int ler_config(int argc, char **argv, ConfigCentral *saida,
               char *erro, size_t tamanho) {
    ConfigCentral c = {0};
    const char *prazo = getenv("PRAZOACEITA");
    const char *maximo = getenv("MAXESTAFETAS");
    const char *bindir = getenv("BINDIR");
    const char *fifo = getenv("CENTRAL_PIPE");
    int viu_p = 0, viu_m = 0;
    c.prazo_aceitacao = PRAZO_PADRAO;
    c.max_estafetas = ESTAFETAS_PADRAO;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-p") == 0 && !viu_p && i + 1 < argc) {
            prazo = argv[++i];
            viu_p = 1;
        } else if (strcmp(argv[i], "-m") == 0 && !viu_m && i + 1 < argc) {
            maximo = argv[++i];
            viu_m = 1;
        } else {
            snprintf(erro, tamanho, "Uso: ./central [-p segundos] [-m numero]; sem repeticoes.");
            return -1;
        }
    }
    if (prazo && inteiro_positivo(prazo, MAX_INTEIRO, &c.prazo_aceitacao)) {
        snprintf(erro, tamanho, "PRAZOACEITA/-p deve ser inteiro positivo ate %d.", MAX_INTEIRO);
        return -1;
    }
    if (maximo && inteiro_positivo(maximo, MAX_ESTAFETAS, &c.max_estafetas)) {
        snprintf(erro, tamanho, "MAXESTAFETAS/-m deve estar entre 1 e %d.", MAX_ESTAFETAS);
        return -1;
    }
    if (!fifo || !*fifo || strlen(fifo) >= sizeof c.central_pipe) {
        snprintf(erro, tamanho, "CENTRAL_PIPE obrigatorio, entre 1 e %d caracteres.", TAM_CAMINHO - 1);
        return -1;
    }
    if (!bindir) bindir = BINDIR_PADRAO;
    if (!*bindir || strlen(bindir) >= sizeof c.bindir) {
        snprintf(erro, tamanho, "BINDIR vazio ou demasiado longo.");
        return -1;
    }
    strcpy(c.central_pipe, fifo);
    strcpy(c.bindir, bindir);
    *saida = c;
    return 0;
}
