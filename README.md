# T2 – Gerenciamento de Memória Virtual no Simulador de Processos

**INF 1316 – Sistemas de Computação**
Extensão do Trabalho 1 com paginação sob demanda, tabelas de páginas, partição de swap simulada (IRQ3) e dois algoritmos de substituição de páginas (local e global).

**Autores:** <!-- TODO: Nome Aluno 1 (matrícula) / Nome Aluno 2 (matrícula) -->

---

## Sumário

1. [Visão geral](#visão-geral)
2. [Arquitetura](#arquitetura)
3. [Estruturas de dados do gerente de memória](#estruturas-de-dados-do-gerente-de-memória)
4. [Fluxo de um acesso à memória](#fluxo-de-um-acesso-à-memória)
5. [Fila de swap e IRQ3](#fila-de-swap-e-irq3)
6. [Algoritmos de substituição](#algoritmos-de-substituição)
7. [Compilação e execução](#compilação-e-execução)
8. [Visualização do estado (Ctrl+Z)](#visualização-do-estado-ctrlz)
9. [Comparação de page faults](#comparação-de-page-faults)
10. [Estrutura do repositório](#estrutura-do-repositório)
11. [O que foi implementado / limitações](#o-que-foi-implementado--limitações)

---

## Visão geral

O simulador é composto por **sete processos Unix** executando em paralelo:

| Processo | Papel |
|---|---|
| `KernelSim` | Simula o núcleo: escalonamento por timesharing, filas de E/S (D1, D2, Swap) e **gerente de memória virtual** |
| `InterControllerSim` | Gera interrupções periódicas/aleatórias (IRQ0–IRQ3) |
| `A1` … `A5` | Processos de aplicação que executam até `MAX` iterações, fazendo syscalls de E/S e acessos a páginas lógicas |

Cada processo `Ax` possui **16 páginas virtuais** (`mem ∈ [0,15]`), e a RAM física possui apenas **32 quadros**. Como 5 × 16 = 80 > 32, há disputa por quadros, gerando page faults e substituições.

Para fins de simulação, **cada troca de página (`mem` muda de valor) é tratada como uma syscall** `access(mem, op)` enviada ao `KernelSim`, assim como as syscalls de E/S para D1/D2.

## Arquitetura

```
           ┌────┐ ┌────┐ ┌────┐ ┌────┐ ┌────┐
           │ A1 │ │ A2 │ │ A3 │ │ A4 │ │ A5 │
           └─┬──┘ └─┬──┘ └─┬──┘ └─┬──┘ └─┬──┘
  syscall(Dx,op) /  │      │      │      │   ▲ SIGSTOP / SIGCONT
  access(mem,op)    ▼      ▼      ▼      ▼   │
         ┌──────────────────────────────────────────┐
         │                KernelSim                 │
IRQ0 ──► │  Escalonador (Round-Robin)               │
IRQ1 ──► │  D1_Queue  D2_Queue  Sw_Queue            │
IRQ2 ──► │  Gerente de Memória:                     │
IRQ3 ──► │    TP[5][16], RAM[32], RAM_free[32]      │
         └──────────────────────────────────────────┘
               ▲
     ┌─────────┴──────────┐
     │ InterControllerSim │
     └────────────────────┘
```

### Interrupções

A cada 500 ms o `InterControllerSim` gera:

| IRQ | Significado | Probabilidade |
|---|---|---|
| IRQ0 | Fim do TimeSlice | 1.0 |
| IRQ1 | Fim de operação em D1 | 0.1 |
| IRQ2 | Fim de operação em D2 | 0.05 |
| IRQ3 | Fim de operação na partição de swap | 0.5 |

<!-- TODO: ajustar se vocês mudaram as probabilidades -->

### Comunicação (IPC)

<!-- TODO: descrever o mecanismo usado, ex.: -->
- Interrupções: **pipe/FIFO** entre `InterControllerSim` e `KernelSim`
- Syscalls dos `Ax`: **memória compartilhada** + sinal de aviso ao `KernelSim`
- Controle dos `Ax`: **SIGSTOP** / **SIGCONT**

## Estruturas de dados do gerente de memória

### Entrada da tabela de páginas (`TPx[16]`)

```c
typedef struct {
    int valid;      // 1 = página está na RAM; 0 = não está
    int frame;      // índice do quadro em RAM[32]
    int modifyBit;  // 1 se o acesso que trouxe/atualizou a página foi escrita (W)
    int when;       // PC do processo no acesso mais recente a essa página
    /* TODO: campos extras, ex.: referencedBit para NRU/Segunda Chance */
} PageTableEntry;

PageTableEntry TP[5][16];
```

| Campo | Por que existe |
|---|---|
| `valid` | Decide entre acesso imediato ou page fault |
| `frame` | Faz a tradução página lógica → quadro físico |
| `modifyBit` | Define se a substituição exige gravar no swap (2 × IRQ3) |
| `when` | Usado pelo algoritmo de substituição para estimar "idade" da página |

### Quadros físicos

```c
typedef struct {
    int pid;   // processo dono (índice 0..4), -1 se livre
    int page;  // página lógica do dono
} Frame;

Frame RAM[32];
int   RAM_free[32];  // 1 = livre, 0 = ocupado
```

### Fila de swap

```c
typedef struct {
    int pid;        // processo que gerou o page fault
    int page;       // página lógica solicitada
    int frame;      // quadro destino (zz)
    int counter;    // IRQ3 extras necessários (1 se página vítima suja, 0 se limpa)
} SwapRequest;
```

## Fluxo de um acesso à memória

Ao receber `access(mem, op)` de `Ax`, o `KernelSim`:

1. Envia **SIGSTOP** para `Ax`.
2. Consulta `TPx[mem].valid`.
3. **Hit** (página na RAM): atualiza `when` (e `modifyBit` se `op == W`), envia **SIGCONT** / coloca `Ax` na fila de prontos.
4. **Page fault**: incrementa o contador de page faults de `Ax` e:
   - **a.** Procura um quadro livre em `RAM_free`. Se achar, aloca, atualiza `TPx[mem]` e desbloqueia `Ax`.
   - **b.** Se a RAM estiver cheia, chama `substitute()` (local ou global), que retorna o quadro vítima `zz`.
   - **c.** Invalida a entrada da página vítima na tabela do seu dono, atualiza `TPx[mem].frame = zz` e insere `(Ax, mem)` no final da `Sw_Queue`.
   - **d.** `Ax` fica bloqueado até a requisição ser concluída via IRQ3.

## Fila de swap e IRQ3

Quando chega uma **IRQ3**, o `KernelSim` retira a requisição do início da `Sw_Queue`:

- **Vítima limpa** (`modifyBit = 0`, `counter = 0`): uma única IRQ3 conclui a paginação. A página é marcada válida e `Ax` volta para a fila de prontos.
- **Vítima suja** (`modifyBit = 1`, `counter = 1`): a primeira IRQ3 representa a escrita da página antiga no swap; o contador é decrementado e a requisição volta para o **final** da `Sw_Queue`. Só quando ela voltar ao início com `counter = 0` e chegar outra IRQ3 a paginação termina.

O `KernelSim` contabiliza, por processo, quantos page faults precisaram de **duas IRQ3**.

## Algoritmos de substituição

Foram implementadas duas rotinas, selecionáveis em tempo de execução:

```c
int local_substitute(Frame RAM[]);   // vítima entre os quadros do próprio Ax
int global_substitute(Frame RAM[]);  // vítima entre quadros de qualquer processo
```

<!-- TODO: descrever o algoritmo escolhido. Exemplo usando NRU + when: -->

**Critério de escolha da vítima** (ambas as versões):

1. Preferir páginas **limpas** (`modifyBit = 0`), pois evitam a segunda IRQ3.
2. Entre as candidatas da mesma classe, escolher a de **menor `when`** (acessada há mais tempo — aproximação de LRU).
3. Só escolher páginas sujas se não houver nenhuma limpa candidata.

**Local:** considera apenas os quadros cujo dono é o próprio `Ax`. Se `Ax` não tiver nenhum quadro na RAM, <!-- TODO: explicar o fallback, ex.: usa a versão global -->.

**Global:** considera todos os 32 quadros, permitindo que `Ax` "roube" um quadro de outro processo `Ay`.

### Como alternar entre os algoritmos

<!-- TODO: ajustar ao que vocês fizeram -->
```bash
./kernelsim local     # usa local_substitute()
./kernelsim global    # usa global_substitute()
```

## Compilação e execução

```bash
make            # compila todos os executáveis
./simulador local    # ou: ./simulador global
```

<!-- TODO: se não houver Makefile, listar os comandos gcc -->

Parâmetros configuráveis (em `config.h` <!-- TODO -->):

| Constante | Valor padrão | Descrição |
|---|---|---|
| `MAX` | <!-- TODO --> | Iterações de cada `Ax` |
| `TIME_SLICE` | 500 ms | Período de IRQ0 |
| `P_1`, `P_2`, `P_3` | 0.1, 0.05, 0.5 | Probabilidades de IRQ1, IRQ2, IRQ3 |
| `NUM_FRAMES` | 32 | Quadros da RAM |
| `NUM_PAGES` | 16 | Páginas virtuais por processo |

## Visualização do estado (Ctrl+Z)

Ao pressionar **Ctrl+Z**, toda a simulação é pausada e o `KernelSim` imprime:

**Para cada processo `A1`–`A5`:**
- PC e última página acessada (`mem`)
- Estado: executando, pronto, bloqueado (em D1, D2 ou Swap, com a operação) ou terminado
- Número de acessos a D1 e D2 até o momento
- Total de page faults e quantos exigiram duas IRQ3
- Tabela de páginas (válida, quadro, M, when)

**Globalmente:**
- Conteúdo dos 32 quadros da RAM (dono, página, bit M)
- Filas `D1_Queue`, `D2_Queue` e `Sw_Queue`

Para retomar: `fg` (ou `kill -CONT <PID_simulador>`).

### Exemplo de saída

<!-- TODO: colar uma saída real do programa -->
```
===== ESTADO DO KERNEL =====
A1  PC=12  mem=7   BLOQUEADO (Swap, R)  D1=1 D2=0  PF=6 (2 com 2xIRQ3)
A2  PC=15  mem=3   EXECUTANDO           D1=0 D2=2  PF=5 (1 com 2xIRQ3)
...
RAM: [0] A1.p7 M=0 | [1] A4.p0 M=1 | ...
Sw_Queue: (A1,7,c=0) (A3,2,c=1)
```

## Comparação de page faults

<!-- TODO: preencher com os resultados de várias execuções -->

| Processo | Local – PF | Local – 2×IRQ3 | Global – PF | Global – 2×IRQ3 |
|---|---|---|---|---|
| A1 | | | | |
| A2 | | | | |
| A3 | | | | |
| A4 | | | | |
| A5 | | | | |
| **Total** | | | | |

**Análise:** <!-- TODO: ex.: a política global tende a ter menos page faults no total porque redistribui quadros conforme a demanda, mas pode prejudicar processos que perdem quadros para outros; a local isola os processos, mas desperdiça quadros de processos ociosos. -->

## Estrutura do repositório

<!-- TODO: ajustar aos nomes reais -->
```
.
├── Makefile
├── README.md
├── kernelsim.c          # escalonador, filas, tratamento de IRQs
├── memory_manager.c     # TP, RAM, page fault, substitute()
├── memory_manager.h
├── intercontroller.c    # geração de IRQ0–IRQ3
├── app.c                # código dos processos A1..A5
├── common.h             # estruturas compartilhadas e constantes
└── relatorio.pdf
```

O gerente de memória está encapsulado em `memory_manager.c`, que expõe ao `KernelSim` apenas:

```c
int  mm_access(int pid, int page, char op, int pc); // HIT, FREE_FRAME ou PAGE_FAULT
void mm_on_irq3(void);                              // trata a cabeça da Sw_Queue
void mm_print_state(void);
```

## O que foi implementado / limitações

- [ ] Tabelas de páginas por processo com `valid`, `frame`, `modifyBit`, `when`
- [ ] `RAM[32]` e `RAM_free[32]`
- [ ] IRQ3 e `Sw_Queue` com contador para páginas sujas
- [ ] `local_substitute()`
- [ ] `global_substitute()`
- [ ] Contagem de page faults e de faults com 2×IRQ3
- [ ] Exibição de estado com Ctrl+Z
- [ ] Comparação entre os dois algoritmos

**Limitações conhecidas:** <!-- TODO -->