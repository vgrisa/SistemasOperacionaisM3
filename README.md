# M3 (trabalho 2) — Arquivos abertos e acesso concorrente (em C++)

Dois processos simulados, **Proc1** e **Proc2**, atualizam o mesmo arquivo `dados.txt`, que começa com
**100**. Proc1 soma **50** e Proc2 soma **30**. Uma execução correta termina com **180**.

| Situação | Mecanismo | Resultado (roteiro P1, P2, P1, P2…) |
| --- | --- | --- |
| **A** — sem sincronização | nenhum | **130**: condição de corrida, a soma de Proc1 se perde |
| **B** — com exclusão mútua | bloqueio do arquivo (mutex com fila FIFO) | **180**: valor consistente |

**Equipe:** Daniel Gonçalves, Vinicius Grisa, Enzo Schork · Prof. Michael D. C. Alves

| Documento | Conteúdo |
| --- | --- |
| [`docs/relatorio/relatorio.pdf`](docs/relatorio/relatorio.pdf) | Relatório técnico (padrão IEEE, A4) |
| [`docs/relatorio/fonte/`](docs/relatorio/fonte/) | Modelo HTML e gerador do PDF |

Repositório original da entrega: [eldanielG/trabSO-ultimo](https://github.com/eldanielG/trabSO-ultimo).

## Arquivos

```
trab2/
├── Makefile                  make, make run, make clean
├── src/
│   ├── so_simulado.hpp/.cpp  "núcleo" simulado: PCB, tabela de descritores, tabela global de
│   │                         arquivos abertos, bloqueio (mutex + fila) e as chamadas
│   │                         sim_open / sim_read / sim_write / sim_lseek / sim_close
│   ├── etapas.hpp/.cpp       FUNÇÃO OBRIGATÓRIA executarEtapa(): executa UMA etapa de um
│   │                         processo e guarda no PCB onde ele parou
│   ├── escalonador.hpp/.cpp  escalonador por roteiro (Situações A e B) e busca exaustiva
│   │                         de todas as intercalações
│   └── main.cpp              linha de comando, cabeçalhos e resumo
└── docs/relatorio/
    ├── relatorio.pdf         relatório entregue
    └── fonte/                modelo.html + gerar_relatorio.py
dados.txt                     gerado: o arquivo compartilhado
```

## Como compilar e executar

Precisa de Linux (ou WSL/Codespaces) e de um compilador C++17 (`g++`).

```bash
cd m3/trab2
make
./simulador      # Situação A, Situação B e o experimento
make clean       # remove o executável e o dados.txt
```

### Opções

| Opção | Descrição | Padrão |
| --- | --- | --- |
| `-a` | só a Situação A (sem sincronização) | |
| `-b` | só a Situação B (com exclusão mútua) | |
| `-e` | só o experimento com todas as intercalações | |
| `-i N` | valor inicial de `dados.txt` | 100 |
| `-1 N` | incremento de Proc1 | 50 |
| `-2 N` | incremento de Proc2 | 30 |
| `-o ROTEIRO` | ordem do escalonador, repetida em ciclo; cada dígito (`1`/`2`) dá **uma etapa** ao processo | `12` |
| `-p` | pausa a cada etapa (ENTER avança); bom para apresentar | |

```bash
./simulador -a                 # condição de corrida: 130
./simulador -b                 # exclusão mútua: 180
./simulador -a -o 1111122222   # sem sincronização, mas em série: 180 (por sorte)
./simulador -b -o 21           # Proc2 pega o bloqueio primeiro: 180
./simulador -a -p              # passo a passo
```

## Fluxo

1. O `main` grava o valor inicial em `dados.txt` e cria os dois PCBs (PID 1001 e 1002).
2. O **escalonador** percorre o roteiro (`12` = P1, P2, P1, P2…) e, a cada vez, chama
   `executarEtapa` **uma vez** para o processo escolhido.
3. `executarEtapa` faz só a etapa em que o processo está e grava no PCB qual é a próxima:

| Situação | Etapas |
| --- | --- |
| A | ABERTURA → LEITURA → ATUALIZACAO → ESCRITA → FINALIZACAO |
| B | ABERTURA → **AQUISICAO** → LEITURA → ATUALIZACAO → ESCRITA → **LIBERACAO** → FINALIZACAO |

4. Na Situação B, quem encontra o bloqueio ocupado entra na **fila FIFO** e fica `BLOQUEADO`. O
   escalonador cede a vez ao outro processo. Na liberação, o bloqueio passa direto ao primeiro da fila.
5. No fim, o programa mostra o valor de `dados.txt` e compara com o esperado (180).

A única diferença entre A e B é o parâmetro `com_exclusao` de `executarEtapa`.

## Exemplo de execução (Situação A)

```
  Passo PID   Proc.  Etapa        Operação                                        Valor  dados.txt
  ------------------------------------------------------------------------------------------------
     1  1001  Proc1  ABERTURA     open("dados.txt", O_RDWR) = fd 3                -      100
     2  1002  Proc2  ABERTURA     open("dados.txt", O_RDWR) = fd 3                -      100
     3  1001  Proc1  LEITURA      read(fd 3) -> valor_local = 100                 100    100
     4  1002  Proc2  LEITURA      read(fd 3) -> valor_local = 100                 100    100
     5  1001  Proc1  ATUALIZACAO  Adiciona 50: 100 + 50 = 150                     150    100
     6  1002  Proc2  ATUALIZACAO  Adiciona 30: 100 + 30 = 130                     130    100
     7  1001  Proc1  ESCRITA      lseek(fd 3, 0) + write(fd 3, "150")             150    150
     8  1002  Proc2  ESCRITA      lseek(fd 3, 0) + write(fd 3, "130")             130    130
     9  1001  Proc1  FINALIZACAO  close(fd 3); processo concluído                 -      130
    10  1002  Proc2  FINALIZACAO  close(fd 3); processo concluído                 -      130
```

Os dois leem 100 antes de alguém gravar (passos 3 e 4). No passo 8, Proc2 grava por cima e a soma de
Proc1 se perde (**lost update**).

O programa também imprime, em momentos-chave, a tabela de PCBs, a tabela de descritores de cada
processo e a tabela global de arquivos abertos:

```
  Tabelas de descritores de arquivo (uma por processo)
    Proc1 (PID 1001):  fd0=stdin  fd1=stdout  fd2=stderr  fd3->global[0]
    Proc2 (PID 1002):  fd0=stdin  fd1=stdout  fd2=stderr  fd3->global[1]
  Tabela global de arquivos abertos (núcleo)
    idx  arquivo      modo     offset  refs  aberto por
    [0]  dados.txt    O_RDWR        0     1  PID 1001
    [1]  dados.txt    O_RDWR        0     1  PID 1002
```

Os dois processos recebem o **mesmo número de fd (3)**, mas cada um aponta para uma entrada
diferente da tabela global, com seu próprio *offset*, como no Linux.

## Experimento: todas as intercalações

O programa percorre todas as ordens possíveis das etapas de P1 e P2:

| Cenário | Intercalações | 130 | 150 | 180 (correto) |
| --- | --- | --- | --- | --- |
| Sem sincronização | 252 | 100 (39,7 %) | 100 (39,7 %) | 52 (20,6 %) |
| Com exclusão mútua | 352 | 0 | 0 | 352 (100 %) |

Sem proteção, o erro só aparece em algumas ordens. Por isso uma condição de corrida é difícil de pegar
em testes. Com o bloqueio, **todas** as ordens dão 180.

## Conformidade com o enunciado

| Requisito | Onde está |
| --- | --- |
| Dois processos com PID | `so::Processo` (PCB), PIDs 1001 e 1002 |
| Equivalentes a `open`, `read`, `write`, `close` | `sim_open`, `sim_read`, `sim_write`, `sim_close` (+ `sim_lseek`) em `so_simulado.cpp` |
| Descritores de arquivo | tabela de fd por processo + tabela global de arquivos abertos |
| Situação A (sem sincronização → 130) | `./simulador -a` |
| Situação B (exclusão mútua → 180) | `./simulador -b`; `adquirirBloqueio` / `liberarBloqueio` |
| **Função própria de controle por etapas, guardando o estado de cada processo** | `executarEtapa` em `etapas.cpp` (estado em `p.etapa`) |
| Implementação em C++ | `src/*.cpp`, C++17 |
| Relatório (IEEE/ABNT) com link do GitHub | [`docs/relatorio/relatorio.pdf`](docs/relatorio/relatorio.pdf) |

## Gerar o relatório de novo

O gerador compila e roda o simulador, extrai registros, tabelas e trechos de código com a numeração
real de linhas e imprime o PDF com o Microsoft Edge em modo headless. Precisa de WSL com o Edge
instalado no Windows:

```bash
cd m3/trab2
python3 docs/relatorio/fonte/gerar_relatorio.py
```
