#include "estafeta.h"
#include "mensagens.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>

/* Funcoes auxiliares locais de leitura, escrita e validacao. */
static int enviar_mensagem(int fd, const void *dados, size_t n) {
    ssize_t r;
    do { r = write(fd, dados, n); } while (r < 0 && errno == EINTR);
    return r == (ssize_t)n ? 0 : -1;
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


static volatile sig_atomic_t terminar;
static void sinal(int n) { (void)n; terminar = 1; }

int main(int argc, char **argv) {
    Estafeta e = {.fd_entrada=-1, .fd_saida=-1};
    const char *principal=getenv("CENTRAL_PIPE");
    int guarda=-1, fd=-1, criou_in=0, criou_out=0, ligado=0, resultado=1;
    size_t recebidos=0, pos=0; int invalida=0;
    MsgResposta resposta; char linha[TAM_LINHA];
    if(argc!=2 || !nome_valido(argv[1])) {
        fprintf(stderr,"Uso: ./estafeta <username> (letras, numeros, _ ou -, ate %d).\n",MAX_USERNAME); return 1;
    }
    if(!principal || !*principal) { fputs("CENTRAL_PIPE obrigatorio.\n",stderr); return 1; }
    strcpy(e.username,argv[1]);
    snprintf(e.entrada,sizeof e.entrada,"/tmp/est_in_%s_%ld.fifo",e.username,(long)getpid());
    snprintf(e.saida,sizeof e.saida,"/tmp/est_out_%s_%ld.fifo",e.username,(long)getpid());
    struct sigaction sa={0}; sa.sa_handler=sinal; sigemptyset(&sa.sa_mask);
    sigaction(SIGINT,&sa,NULL); sigaction(SIGTERM,&sa,NULL); signal(SIGPIPE,SIG_IGN);
    setbuf(stdout,NULL);
    struct stat s;
    if(lstat(principal,&s) || !S_ISFIFO(s.st_mode)) { puts("Central indisponivel."); goto fim; }
    fd=open(principal,O_WRONLY|O_NONBLOCK);
    if(fd<0) { puts("Central indisponivel."); goto fim; }
    if(mkfifo(e.entrada,0600)) { perror("Criar canal de entrada"); goto fim; } criou_in=1;
    if(mkfifo(e.saida,0600)) { perror("Criar canal de saida"); goto fim; } criou_out=1;
    /* Abrir TODOS os canais antes de publicar o registo elimina a corrida
     * entre o open da central e o open do estafeta. O guarda e temporario. */
    e.fd_entrada=open(e.entrada,O_RDONLY|O_NONBLOCK);
    guarda=open(e.entrada,O_WRONLY|O_NONBLOCK);
    e.fd_saida=open(e.saida,O_RDWR|O_NONBLOCK);
    if(e.fd_entrada<0 || guarda<0 || e.fd_saida<0 || e.fd_entrada>=FD_SETSIZE) goto fim;
    MsgRegisto reg={0};
    strcpy(reg.tipo,"RegistoEst"); strcpy(reg.username,e.username); reg.pid=getpid();
    strcpy(reg.entrada,e.entrada); strcpy(reg.saida,e.saida);
    if(enviar_mensagem(fd,&reg,sizeof reg)) { perror("Registar"); goto fim; }
    close(fd); fd=-1;
    time_t inicio=time(NULL);
    resultado=0;
    while(!terminar) {
        fd_set leitura; FD_ZERO(&leitura); FD_SET(e.fd_entrada,&leitura);
        if(ligado) FD_SET(STDIN_FILENO,&leitura);
        struct timeval espera={1,0};
        int r=select(e.fd_entrada+1,&leitura,NULL,NULL,&espera);
        if(r<0) { if(errno==EINTR) continue; resultado=1; break; }
        if(!ligado && time(NULL)-inicio>=5) { puts("Central nao confirmou o registo."); resultado=1; break; }
        if(FD_ISSET(e.fd_entrada,&leitura)) {
            ssize_t n=read(e.fd_entrada,(char *)&resposta+recebidos,sizeof resposta-recebidos);
            if(!n) { puts("Central desligou; a terminar."); break; }
            if(n<0) { if(errno==EINTR || errno==EAGAIN) continue; resultado=1; break; }
            recebidos+=(size_t)n;
            if(recebidos==sizeof resposta) {
                recebidos=0;
                if(!texto_valido(resposta.tipo,sizeof resposta.tipo) || !texto_valido(resposta.texto,sizeof resposta.texto)) {
                    puts("Resposta invalida da central."); resultado=1; break;
                }
                printf("\n[CENTRAL] %s\n",resposta.texto);
                if(!strcmp(resposta.tipo,"ErroReg")) { resultado=1; break; }
                if(!strcmp(resposta.tipo,"Encerra")) break;
                if(!strcmp(resposta.tipo,"RegOK")) { ligado=1; close(guarda); guarda=-1; }
                if(ligado) printf("%s> ",e.username);
            }
        }
        if(ligado && FD_ISSET(STDIN_FILENO,&leitura)) {
            char ch; ssize_t n=read(STDIN_FILENO,&ch,1);
            if(n<0) { if(errno==EINTR) continue; break; }
            if(!n) { puts("EOF: a terminar estafeta."); break; }
            if(ch=='\n') {
                linha[pos]='\0';
                if(invalida) puts("Erro: linha demasiado longa ou com NUL.");
                else if(pos) {
                    MsgComando m={0}; strcpy(m.tipo,"Comando"); strcpy(m.username,e.username); strcpy(m.texto,linha);
                    if(enviar_mensagem(e.fd_saida,&m,sizeof m)) { puts("Canal para central indisponivel."); resultado=1; break; }
                }
                pos=0; invalida=0;
            } else {
                if(!ch || pos+1>=sizeof linha) invalida=1;
                if(!invalida) linha[pos++]=ch;
            }
        }
    }
fim:
    if(fd>=0) close(fd);
    if(guarda>=0) close(guarda);
    if(e.fd_entrada>=0) close(e.fd_entrada);
    if(e.fd_saida>=0) close(e.fd_saida);
    if(criou_in) unlink(e.entrada);
    if(criou_out) unlink(e.saida);
    return resultado;
}
