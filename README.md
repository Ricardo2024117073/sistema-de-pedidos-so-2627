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

Versão do checkpoint entregue por Ricardo Santos (2024117073) e Yasmine Pina (2024153072), importada do ZIP fornecido em 16/11/2026. O código, o makefile e o relatório foram preservados tal como constam desse ZIP.

- `Relatório do Checkpoint SO.pdf`: relatório incluído na entrega.
- O ZIP original completo e a cópia de segurança da versão local anterior estão em `apoio_nao_entregar/`, fora deste repositório.
- Executáveis, ficheiros `.o`, testes de desenvolvimento e materiais das aulas ficam fora do Git.

O makefile entregue também inclui `make run`, que define `CENTRAL_PIPE=/tmp/pipe_central` antes de arrancar. Para localizar o tarifador na pasta de apoio, define `BINDIR` conforme indicado acima.

Os resultados de testes de versões anteriores não constituem validação desta entrega.
