# Sistema de pedidos — SO 2026/2027

Implementação da Meta 1 do trabalho ENTREGA-SO, em C para Linux.

## Compilar e executar

Requisitos: Linux, GCC, make e um executável `tarifador` compatível com o protocolo do enunciado. O tarifador não está incluído neste repositório.

```bash
make
export CENTRAL_PIPE=/tmp/entrega_so_central
export BINDIR="/caminho/para/a/pasta/do/tarifador"
./central
```

As opções `-p <prazo>` e `-m <max_estafetas>` substituem os valores das variáveis `PRAZOACEITA` e `MAXESTAFETAS`. Os valores por omissão são 30 e 10, respetivamente.

Exemplo de comandos na consola:

```text
stats
pedido restaurante_ze isec 2.4
encerra
```

Para limpar os ficheiros compilados: `make clean`.

## Organização

- `central.c` / `central.h`: processo central, ciclo de execução, comunicação com o tarifador e limpeza de recursos.
- `config.c` / `config.h`: configuração e argumentos.
- `comandos.c` / `comandos.h`: interpretação e validação de comandos.
- `comum.h`, `mensagens.h`, `estafeta.h`: constantes e estruturas partilhadas.
- `makefile`: compilação.

## Estado

A validação de desenvolvimento passou 52 verificações com um tarifador simulado, incluindo execução no Debian. A integração com o tarifador oficial continua por validar quando for disponibilizado.

Este repositório contém o código da Meta 1. Os testes de desenvolvimento, o simulador, os materiais das aulas e os ficheiros temporários ficam fora do repositório. O relatório, a declaração de autoria/contribuições e o anexo de utilização de IA exigidos pelo enunciado ainda têm de ser concluídos para a entrega.
