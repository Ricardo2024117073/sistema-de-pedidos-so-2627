# Sistema de pedidos e entregas

Projeto de **Sistemas Operativos** do Instituto Superior de Engenharia de Coimbra (ISEC), desenvolvido em C para Linux no ano letivo de 2026/2027.

O sistema simula uma central de entregas. Cada pedido indica a origem, o destino e o peso. A central consulta um tarifador, anuncia o pedido aos estafetas livres e atribui a entrega ao primeiro estafeta cuja aceitação válida processar. Quando a entrega termina, a central atualiza os ganhos do estafeta e as estatísticas globais.

O projeto explora comunicação entre processos, sincronização de threads e gestão de recursos em ambiente POSIX.

## Arquitetura

```mermaid
flowchart LR
    G[Gerador] -->|Pedidos no FIFO principal| C[Central]
    E[Estafeta] -->|Registo no FIFO principal| C
    E -->|Comandos no FIFO privado| C
    C -->|Anúncios e respostas no FIFO privado| E
    C -->|Origem, destino e peso| T[Tarifador]
    T -->|Distância e valor| C
```

- **Central** — mantém os pedidos, os registos e os ganhos. As threads de leitura colocam eventos numa fila protegida por um mutex e variáveis de condição. A thread principal processa os eventos e decide as atribuições.
- **Tarifador** — executável externo fornecido pelos docentes. A central inicia uma única instância com `fork()` e `execl()` e comunica com ela através de dois pipes anónimos, um em cada sentido.
- **Estafeta** — cria dois FIFOs privados com o nome de utilizador e o PID. Usa `select()` para acompanhar o teclado e as respostas da central. Cada ligação recebe um número de sessão para distinguir eventos antigos quando uma posição é reutilizada.
- **Gerador** — produz pedidos automaticamente em segundo plano. Partilha o FIFO principal com os pedidos de registo dos estafetas.

## Compilação

É necessário Linux com GCC, Make e suporte a threads POSIX. Na raiz do repositório, executa

```bash
make
```

O comando cria `central`, `estafeta` e `gerador`. Para compilar apenas um programa, usa o respetivo alvo, por exemplo `make central`. O comando `make clean` remove os executáveis e os ficheiros objeto.

**Dependência de execução** — o binário oficial `tarifador` para Linux x86-64 é distribuído separadamente pelos docentes. Para seguir o exemplo, coloca-o em `~/TP2627/apoio_nao_entregar/bin_oficial/` ou adapta `BINDIR` à pasta onde o guardaste.

## Primeira entrega

Abre dois terminais na raiz do repositório. Mantém a central em execução enquanto usas o estafeta. O valor de `CENTRAL_PIPE` tem de ser igual em todos os terminais.

### 1. Iniciar a central no terminal 1

```bash
export CENTRAL_PIPE=/tmp/entrega_so_central
export BINDIR="$HOME/TP2627/apoio_nao_entregar/bin_oficial"
chmod u+x "$BINDIR/tarifador"
./central -p 120 -m 2
```

A central aceita até dois estafetas ligados e dá 120 segundos para aceitar cada novo pedido.

### 2. Registar um estafeta no terminal 2

```bash
export CENTRAL_PIPE=/tmp/entrega_so_central
./estafeta ricardo
```

Aguarda a confirmação do registo. Para testar com dois estafetas, repete este passo num terceiro terminal com outro nome, por exemplo `./estafeta yasmine`.

### 3. Criar um pedido no terminal 1

Quando aparecer `central>`, introduz os comandos internos da central.

```text
estafetas
pedido restaurante_ze isec 2.4
pedidos
```

No teste com o tarifador oficial, este percurso com 2,4 kg devolveu **3,100 km e 4,85 €**. O anúncio inclui o identificador do pedido.

### 4. Aceitar e concluir no terminal 2

No prompt `ricardo>`, substitui o número abaixo pelo ID anunciado, sem o símbolo `#`.

```text
aceita 2147483647
estado
entregue
ganhos
```

O estado passa a ocupado quando a central confirma a atribuição. Os ganhos só aumentam após `entregue`. No terminal 1, executa `stats` para consultar o total concluído.

## Testes adicionais

| Cenário | Como testar | Resultado esperado |
| --- | --- | --- |
| Atribuição exclusiva | Dois estafetas livres tentam aceitar o mesmo ID antes da conclusão. | Apenas um recebe a entrega. |
| Expiração | Na central, executa `prazo 5`, cria um pedido e deixa passar cinco segundos sem o aceitar. | O pedido sai da lista de ativos e o contador de expirados aumenta. |
| Saída voluntária | Um estafeta com uma entrega em curso executa `sai`. | O pedido volta aos pendentes com o tempo que restava quando foi aceite. |
| Desconexão | Durante uma entrega, termina o estafeta com Ctrl+C. | A central regista o pedido como perdido. |

A central guarda um limite de aceitação por pedido. Quando a fila está vazia, `pthread_cond_timedwait()` permite aguardar pelo próximo evento ou pelo prazo mais próximo. A função `prazos()` verifica os pedidos pendentes. Alterar o prazo afeta apenas pedidos novos.

### Gerar pedidos automaticamente

Com a central ativa, executa num terminal livre na raiz do projeto

```bash
export CENTRAL_PIPE=/tmp/entrega_so_central
export INTMIN=3
export INTMAX=5
./gerador 4
```

O gerador mostra o PID e liberta o terminal. Neste exemplo envia um pedido a cada 3 a 5 segundos. O argumento `4` identifica o gerador e o primeiro pedido recebe o ID `4001`.

Para terminar a demonstração, escreve `encerra` na central. Os estafetas ligados recebem um aviso e o gerador termina quando deteta que a central deixou de estar disponível.

## Configuração

| Variável | Opção da central | Valor por omissão | Função |
| --- | --- | --- | --- |
| `CENTRAL_PIPE` | — | Obrigatória | Caminho do FIFO principal nos três programas |
| `BINDIR` | — | `.` | Diretório que contém o tarifador |
| `PRAZOACEITA` | `-p` | 30 | Prazo de aceitação em segundos |
| `MAXESTAFETAS` | `-m` | 10 | Máximo de estafetas ligados, entre 1 e 20 |
| `INTMIN` / `INTMAX` | — | 2 / 10 | Intervalos mínimo e máximo do gerador em segundos |

As opções `-p` e `-m` têm prioridade sobre as variáveis de ambiente. A central usa o marcador `/tmp/entrega_so_central.lock` para impedir duas instâncias em simultâneo.

## Autores

Ricardo Santos e Yasmine Pina · Turma P9 · ISEC

O [relatório do projeto](Relatorio_Meta_Final.pdf) descreve as decisões de implementação e os testes realizados.
