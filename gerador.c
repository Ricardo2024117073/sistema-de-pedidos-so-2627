#include "mensagens.h"
#include "config.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Funcoes auxiliares locais de leitura, escrita e validacao. */
static int enviar_mensagem(int fd, const void *dados, size_t n) {
    ssize_t r;
    do { r = write(fd, dados, n); } while (r < 0 && errno == EINTR);
    return r == (ssize_t)n ? 0 : -1;
}


static volatile sig_atomic_t terminar;
static void sinal(int n) { (void)n; terminar=1; }
int main(int argc,char **argv) {
    int id, minimo=INTMIN_PADRAO, maximo=INTMAX_PADRAO;
    const char *fifo=getenv("CENTRAL_PIPE"), *smin=getenv("INTMIN"), *smax=getenv("INTMAX");
    if(argc!=2 || inteiro_positivo(argv[1],MAX_INTEIRO/1000-1,&id)) {
        fputs("Uso: ./gerador <id positivo>\n",stderr); return 1;
    }
    if(!fifo || !*fifo || (smin && inteiro_positivo(smin,MAX_INTEIRO,&minimo)) ||
       (smax && inteiro_positivo(smax,MAX_INTEIRO,&maximo)) || minimo>maximo) {
        fputs("CENTRAL_PIPE/INTMIN/INTMAX invalidos.\n",stderr); return 1;
    }
    struct stat s;
    if(lstat(fifo,&s) || !S_ISFIFO(s.st_mode)) { fputs("Central indisponivel.\n",stderr); return 1; }
    int fd=open(fifo,O_WRONLY|O_NONBLOCK);
    if(fd<0) { perror("Central indisponivel"); return 1; }
    struct sigaction sa={0}; sa.sa_handler=sinal; sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM,&sa,NULL); sigaction(SIGINT,&sa,NULL); signal(SIGPIPE,SIG_IGN);
    fflush(NULL);
    pid_t filho=fork();
    if(filho<0) { perror("fork"); close(fd); return 1; }
    if(filho>0) { printf("Gerador em background: PID %ld\n",(long)filho); close(fd); return 0; }
    close(STDIN_FILENO);
    srand((unsigned)time(NULL) ^ (unsigned)getpid());
    const char *locais[]={"restaurante_ze","isec","estadio","farmacia_lopes","solum","celas"};
    long sequencia=0;
    while(!terminar) {
        int espera=minimo;
        if(maximo>minimo) espera += rand() % (maximo-minimo+1);
        /* Reabrir verifica a presenca de leitores, sem enviar mensagens falsas.
         * A verificacao de existencia nao usa ficheiros regulares. */
        for(int i=0;i<espera && !terminar;i++) {
            sleep(1);
            int teste=open(fifo,O_WRONLY|O_NONBLOCK);
            if(teste<0) { terminar=1; break; }
            close(teste);
        }
        if(terminar) break;
        long numero=(long)id*1000 + ++sequencia;
        if(numero>MAX_INTEIRO) { fputs("Identificadores esgotados.\n",stderr); break; }
        int a=rand()%6, b=(a+1+rand()%5)%6;
        double peso=0.5+(rand()%96)/10.0;
        MsgPedidoGerador m={0}; strcpy(m.tipo,"pedido");
        int n=snprintf(m.corpo,sizeof m.corpo,"%ld %s %s %.1f",numero,locais[a],locais[b],peso);
        if(n<0 || (size_t)n>=sizeof m.corpo) { fputs("Pedido demasiado longo.\n",stderr); break; }
        if(enviar_mensagem(fd,&m,sizeof m)) {
            if(errno==EAGAIN) { fputs("FIFO cheio: pedido descartado pelo gerador.\n",stderr); continue; }
            break;
        }
    }
    close(fd);
    return 0;
}
