# Checklist T2 (prazo: 1/dez, 23:59)

## 1. `common.h` (novo)
- [x] Criar o `common.h` com include guard
- [x] `#ifndef MAX` / `#define MAX 5000` (para poder sobrescrever com `make MAX=60`)
- [x] `NUM_APPS 5`, `NUM_PAGES 16`, `NUM_FRAMES 32`
- [x] Mover para cá `Estado` e `OpPendente`, e acrescentar `EXECUCAO` em `OpPendente`
- [x] Criar o enum `Dispositivo {SEM_DISPOSITIVO, D1, D2, SWAP}`
- [x] Mover `Processo` para cá: tirar `n` e acrescentar `mem`, `dispositivo`, `acessosD1`, `acessosD2`

## 2. `app.c`
- [x] Remover as structs locais e incluir `common.h`
- [x] `chamar_syscall(Dispositivo dx, OpPendente op)`, sem o parâmetro `N`
- [x] Criar `chamar_access(int mem, OpPendente op)`, que envia o evento `20 + indice`
- [x] Começar com `PC = 0` (para rodar exatamente `MAX` iterações)
- [x] Sortear a `mem` inicial e chamar `chamar_access` antes do loop
- [x] 30% de chance de trocar de página, e só chamar `access` se a página for **diferente** da atual
- [x] Op da memória: `mem % 2` → R, senão W
- [x] Syscall de dispositivo com 15% de chance: `d % 2` → D1/D2; `d % 3` → R/W/X
- [x] Garantir que nenhum `printf` vá para o stdout do app (o stdout é o pipe)

## 3. `interController.c`
- [ ] `P1 10`, `P2 5`, `P3 50`
- [ ] Gerar a IRQ3 (`irq = 3`)

## 4. `memory_manager.h` / `.c` (novo)
- [ ] Structs `PageTableEntry`, `Frame` e `SwapRequest` (com `op` e `pc`)
- [ ] Constantes `HIT`, `FREE_FRAME`, `PAGE_FAULT`
- [ ] Estado `static`: `TP`, `RAM`, `RAM_free`, `Sw_Queue`, `tamSw`, `pageFaults[]`, `pageFaultsSujos[]`
- [ ] `mm_init(usarGlobal)`: zerar as estruturas e escolher o ponteiro `substitute`
- [ ] `mm_access`, nos casos:
  - [ ] HIT: atualizar `when`, e `modifyBit` se a op for W
  - [ ] Quadro livre: alocar e retornar `FREE_FRAME`
  - [ ] Sem quadro livre: chamar `substitute()`, invalidar a vítima na TP do dono, reservar o quadro, enfileirar com `counter = suja`, contar o PF sujo
- [ ] `mm_on_irq3`: se `counter > 0`, decrementar e mandar a requisição para o final da fila; senão validar a TP e retornar o pid
- [ ] `escolherVitima`: pular quadros livres e em trânsito (TP inválida); preferir M=0 e, depois, o menor `when`
- [ ] `local_substitute(pid)`, com fallback global quando o Ax não tem quadros
- [ ] `global_substitute(pid)`
- [ ] `mm_release_process(pid)`
- [ ] `mm_print_state()`: PF e PF sujos por processo, TPs, os 32 quadros e a `Sw_Queue`

## 5. `kernelSim.c`
- [ ] Incluir `common.h` e `memory_manager.h`, removendo as structs locais
- [ ] Trocar todos os `6` por `NUM_APPS`
- [ ] Ler `argv[1]` (`local` ou `global`) e chamar `mm_init`
- [ ] (Opcional) Fazer os forks dentro de um `for`
- [ ] Extrair a função `escalonarProximo()`
- [ ] `filaLeitura`/`filaEscrita` → `filaD1`/`filaD2`, removendo `buffer` e `n`
- [ ] Tornar `filaD1` e `filaD2` globais, para o Ctrl+Z conseguir imprimi-las
- [ ] IRQ1/IRQ2: desenfileirar e fazer `opPendente = NENHUM`, `dispositivo = SEM_DISPOSITIVO`, `estado = PRONTO`
- [ ] Syscall `10 + i`: limitar a faixa a `< 10 + NUM_APPS`, enfileirar pelo dispositivo e contar D1/D2
- [ ] Access `20 + i`: SIGSTOP e `mm_access`; em page fault, bloquear em SWAP; em hit ou quadro livre, liberar e dar SIGCONT se for o `atual`
- [ ] IRQ3: `mm_on_irq3`, e deixar o processo devolvido como PRONTO
- [ ] Chamar `mm_release_process` em `verificarTerminados`
- [ ] Chamar `mm_print_state()` ao encerrar (relatório final)

## 6. Ctrl+Z (`tabelaProcessos`)
- [ ] Colunas: A1..A5, PID, PC, mem, Estado, Dispositivo, Op, D1, D2
- [ ] Trocar `"pipe%d"` pelo campo `dispositivo`
- [ ] Chamar `mm_print_state()`
- [ ] Imprimir `filaD1` e `filaD2`
- [ ] Se o `read` falhar depois do `fg`, trocar por `sigaction` com `SA_RESTART`

## 7. Makefile
- [ ] Alvos `all`, `kernelSim` (junto com `memory_manager.c`), `app`, `interController`, `clean`
- [ ] Repassar `-DMAX=$(MAX)` na compilação

## 8. Testes
- [ ] Teste de fumaça com `MAX=20` (os primeiros 32 PF ocupam quadros livres)
- [ ] Ver no log uma requisição suja voltar para o fim da `Sw_Queue` (2×IRQ3)
- [ ] Ctrl+Z com processos executando, pronto, em D1, em D2, em Swap e terminado
- [ ] Rodar o `fg` e conferir que só o `atual` volta a executar
- [ ] Todos os processos terminam com PC = `MAX`

## 9. Comparação dos algoritmos
- [ ] (Opcional) `srand(indice + 1)` no app, para uma comparação justa
- [ ] 3 a 5 execuções com `local` e salvar as saídas
- [ ] 3 a 5 execuções com `global` e salvar as saídas
- [ ] Preencher a tabela do README com PF e 2×IRQ3 por processo e o total
- [ ] Escrever a análise dos resultados

## 10. README e relatório
- [ ] Nomes de arquivos e assinaturas corretos
- [ ] Autores
- [ ] IPC, probabilidades e `MAX`
- [ ] Explicação do algoritmo, do fallback do local e da limitação do `when` na política global
- [ ] Colar uma saída real do Ctrl+Z
- [ ] Marcar a seção "implementado/limitações"
- [ ] Revisar as 8 perguntas da arguição com a dupla

## 11. Entrega
- [ ] `make clean && make` sem warnings
- [ ] Commit final
- [ ] Enviar código e relatório por e-mail até **1/dez, 23:59**
- [ ] Apresentação em **3/dez, 11–13h** (a dupla precisa estar presente)
