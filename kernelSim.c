#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/shm.h>
#include <sys/ipc.h>
#include "common.h"
#include "memory_manager.h"
#include <signal.h>


// VARIÁVEIS GLOBAIS!!!!!
Processo *processos;
int atual = -1;
int pidInter = -1; // PID do InterControllerSim (usado pelo handler do Ctrl+Z)
int filaD1[NUM_APPS];
int tamD1 = 0;

int filaD2[NUM_APPS];
int tamD2 = 0;
//////////////////////////

int escolherProximoPronto(Processo *processos, int atual)
{
    int inicio = (atual == -1) ? 0 : (atual + 1) % NUM_APPS;
    for (int i = 0; i < NUM_APPS; i++)
    {
        int idx = (inicio + i) % NUM_APPS;
        if (processos[idx].estado == PRONTO)
        {
            return idx;
        }
    }
    return -1;
}

void verificarTerminados(Processo *processos, int *atual)
{
    int p;
    while ((p = waitpid(-1, NULL, WNOHANG)) > 0)
    {
        for (int i = 0; i < NUM_APPS; i++)
        {
            if (processos[i].pid == p)
            {
                processos[i].estado = TERMINADO;
                mm_release_process(i);
                printf("[Kernel] A%d terminou (pc=%d)\n", i + 1, processos[i].pc);
                if (*atual == i)
                {
                    *atual = -1;
                }
            }
        }
    }
}


int verificarTodosTerminaram(Processo *processos)
{
    for (int i = 0; i < NUM_APPS; i++)
    {
        if (processos[i].estado != TERMINADO)
        {
            return 0;
        }
    }
    return 1;
}

void escalonarProximo(void){
    int proximo = escolherProximoPronto(processos, atual);
    if (proximo != -1)
    {
        atual = proximo;
        processos[atual].estado = EXECUTANDO;
        printf("[Kernel] A%d executando (pc=%d)\n", atual + 1, processos[atual].pc);
        kill(processos[atual].pid, SIGCONT);
    }
    else
    {
        atual = -1;
    }
}

// Essa função aqui vai ser usada como sigtstp handler
void tabelaProcessos(int sig)
{
    (void)sig;

    // Pausa explicitamente o InterControllerSim e o processo em execucao.
    // Assim a simulacao inteira para tanto com Ctrl+Z no terminal (que ja manda
    // SIGTSTP ao grupo todo) quanto com "kill -TSTP <PID do kernelSim>".
    // Os demais Ax ja estao parados (prontos ou bloqueados).
    if (pidInter > 0)
    {
        kill(pidInter, SIGSTOP);
    }
    if (atual != -1)
    {
        kill(processos[atual].pid, SIGSTOP);
    }

    printf("\n===== ESTADO DO KERNEL (Ctrl+Z) =====\n");
    printf("App |  PID  |  PC | mem |   Estado   | Dispositivo |    Op    | D1 | D2 | Sw\n");
    printf("-----------------------------------------------------------------------------\n");

    for (int i = 0; i < NUM_APPS; i++)
    {
        const char *est = (processos[i].estado == PRONTO)     ? "PRONTO" :
                          (processos[i].estado == BLOQUEADO)  ? "BLOQUEADO" :
                          (processos[i].estado == EXECUTANDO) ? "EXECUTANDO" : "TERMINADO";

        const char *op  = (processos[i].opPendente == NENHUM)  ? "-" :
                          (processos[i].opPendente == LEITURA) ? "LEITURA" :
                          (processos[i].opPendente == ESCRITA) ? "ESCRITA" : "EXECUCAO";

        const char *disp = (processos[i].dispositivo == D1)   ? "D1" :
                           (processos[i].dispositivo == D2)   ? "D2" :
                           (processos[i].dispositivo == SWAP) ? "SWAP" : "-";

        printf(" A%d | %5d | %3d | %3d | %-10s | %-11s | %-8s | %2d | %2d | %2d\n",
               i + 1, processos[i].pid, processos[i].pc, processos[i].mem,
               est, disp, op, processos[i].acessosD1, processos[i].acessosD2,
               processos[i].acessosSwap);
    }

    printf("\n--- Filas de E/S ---\n");
    printf("D1_Queue:");
    if (tamD1 == 0) printf(" (vazia)");
    for (int i = 0; i < tamD1; i++) printf(" A%d", filaD1[i] + 1);
    printf("\n");

    printf("D2_Queue:");
    if (tamD2 == 0) printf(" (vazia)");
    for (int i = 0; i < tamD2; i++) printf(" A%d", filaD2[i] + 1);
    printf("\n");

    mm_print_state();
    fflush(stdout);

    raise(SIGSTOP); // o kernel para aqui ate receber SIGCONT (fg ou kill -CONT)

    // Retomada: o "fg" do terminal manda SIGCONT para o grupo todo, entao
    // re-para quem nao estava executando; "kill -CONT" acorda so o kernel,
    // entao retoma explicitamente o processo atual e o InterControllerSim.
    for (int i = 0; i < NUM_APPS; i++)
    {
        if (i != atual && processos[i].estado != TERMINADO)
        {
            kill(processos[i].pid, SIGSTOP);
        }
    }
    if (atual != -1)
    {
        kill(processos[atual].pid, SIGCONT);
    }
    if (pidInter > 0)
    {
        kill(pidInter, SIGCONT);
    }
}

int main(int argc, char *argv[])
{
    int usarGlobal = 0;
    
    if (argc >= 2 && strcmp(argv[1], "global") == 0)
    {
        usarGlobal = 1;
    }
    mm_init(usarGlobal);
    printf("Inicializando kernelSim (politica: %s)...\n", usarGlobal ? "global" : "local");

    int fd[2];
    if(pipe(fd) == -1)
    {
        perror("Erro ao criar pipe");
        exit(1);
    }

    int shmid = shmget(IPC_PRIVATE, sizeof(Processo) * NUM_APPS, IPC_CREAT | 0666);
    if(shmid < 0)
    {
        perror("Erro ao criar memoria compartilhada com shmget");
        exit(1);
    }

    processos = (Processo *)shmat(shmid, NULL, 0);
    if (processos ==  (void *)-1)
    {
        perror("Erro ao anexar memoria compartilhada com shmat");
        exit(1);
    }
    struct sigaction sa;
    sa.sa_handler = tabelaProcessos;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGTSTP, &sa, NULL);
    
    char shmid_str[20];
    sprintf(shmid_str, "%d", shmid);
    // 3. Inicializar cada posicao da tabela de processos (PCB)
    for (int i = 0; i < NUM_APPS; i++)
    {
        processos[i].pid = 0;
        processos[i].pc = 0;
        processos[i].mem = -1;
        processos[i].estado = PRONTO;
        processos[i].opPendente = NENHUM;
        processos[i].dispositivo = SEM_DISPOSITIVO;
        processos[i].acessosLeitura = 0;
        processos[i].acessosEscrita = 0;
        processos[i].acessosD1 = 0;
        processos[i].acessosD2 = 0;
        processos[i].acessosSwap = 0;
    }

    // 4. Preencher o PID de cada processo logo apos o fork correspondente
        for (int i = 0; i < NUM_APPS; i++)
    {
        int pid = fork();
        if (pid < 0)
        {
            perror("Erro ao criar aplicacao");
            exit(1);
        }
        else if (pid == 0)
        {
            char idx_str[10];
            sprintf(idx_str, "%d", i);
            close(fd[0]);
            dup2(fd[1], 1);
            close(fd[1]);
            execl("./app", "app", idx_str, shmid_str, NULL);
            perror("Erro ao executar aplicacao");
            exit(1);
        }
        else
        {
            processos[i].pid = pid;
            kill(pid, SIGSTOP);
        }
    }
    // Cria o processo InterControllerSim!!
    pidInter = fork();
    if (pidInter < 0)
    {
        perror("Erro ao criar InterControllerSim");
        exit(1);
    }
    else if (pidInter == 0)
    {
        close(fd[0]);
        dup2(fd[1], 1);
        close(fd[1]);
        execl("./interController", "interController", NULL);
        perror("Erro ao executar o InterControllerSim");
        exit(1);
    }
    // Criou todos os filhos!! 
    close(fd[1]);
    dup2(fd[0], 0);
    close(fd[0]);
    
    int msg;

    while (1)
    {
        if (read(0, &msg, sizeof(int)) <= 0)
        {
            perror("[Kernel] Erro na leitura do pipe de eventos");
            exit(1);
        }

        //Atualiza quem ja terminou
        verificarTerminados(processos, &atual);

        //Condicao de saida: todos os 6 processos terminaram?
        if (verificarTodosTerminaram(processos))
        {
            printf("[Kernel] Todos os processos terminaram. Encerrando kernelSim...\n");
            break;
        }

        if (msg == 0)
        {
            printf("[Kernel] IRQ0 recebido\n");
            if (atual != -1)
            {
                kill(processos[atual].pid, SIGSTOP);
                if (processos[atual].estado != TERMINADO)
                {
                    processos[atual].estado = PRONTO;
                }
            }
            escalonarProximo();
        }
                else if (msg == 1)
        {
            printf("[Kernel] IRQ1 (D1) recebido\n");
            if (tamD1 > 0)
            {
                int j = filaD1[0];
                for (int k = 0; k < tamD1 - 1; k++) filaD1[k] = filaD1[k + 1];
                tamD1--;

                processos[j].opPendente = NENHUM;
                processos[j].dispositivo = SEM_DISPOSITIVO;
                processos[j].estado = PRONTO;
                printf("[Kernel] A%d desbloqueado de D1 (PRONTO)\n", j + 1);
            }
        }
        else if (msg == 2)
        {
            printf("[Kernel] IRQ2 (D2) recebido\n");
            if (tamD2 > 0)
            {
                int j = filaD2[0];
                for (int k = 0; k < tamD2 - 1; k++) filaD2[k] = filaD2[k + 1];
                tamD2--;

                processos[j].opPendente = NENHUM;
                processos[j].dispositivo = SEM_DISPOSITIVO;
                processos[j].estado = PRONTO;
                printf("[Kernel] A%d desbloqueado de D2 (PRONTO)\n", j + 1);
            }
        }
        else if (msg == 3)
        {
            printf("[Kernel] IRQ3 (Swap) recebido\n");
            int j = mm_on_irq3();
            if (j != -1)
            {
                processos[j].opPendente = NENHUM;
                processos[j].dispositivo = SEM_DISPOSITIVO;
                processos[j].estado = PRONTO;
                printf("[Kernel] A%d desbloqueado do SWAP (PRONTO)\n", j + 1);
            }
        }
        else if (msg >= 10 && msg < 10 + NUM_APPS)
        {
            int i = msg - 10;
            kill(processos[i].pid, SIGSTOP);
            processos[i].estado = BLOQUEADO;

            if (processos[i].dispositivo == D1)
            {
                processos[i].acessosD1++;
                filaD1[tamD1++] = i;
                printf("[Kernel] Syscall D1 de A%d (BLOQUEADO)\n", i + 1);
            }
            else if (processos[i].dispositivo == D2)
            {
                processos[i].acessosD2++;
                filaD2[tamD2++] = i;
                printf("[Kernel] Syscall D2 de A%d (BLOQUEADO)\n", i + 1);
            }

            if (i == atual)
            {
                atual = -1;
                escalonarProximo();
            }
        }
        else if (msg >= 20 && msg < 20 + NUM_APPS)
        {
            int i = msg - 20;
            kill(processos[i].pid, SIGSTOP);

            char op = (processos[i].opPendente == ESCRITA) ? 'W' : 'R';
            int res = mm_access(i, processos[i].mem, op, processos[i].pc);

            if (res == PAGE_FAULT)
            {
                processos[i].estado = BLOQUEADO;
                processos[i].dispositivo = SWAP;
                processos[i].acessosSwap++;
                printf("[Kernel] Page Fault de A%d (p=%d, op=%c) -> BLOQUEADO em SWAP\n",
                       i + 1, processos[i].mem, op);
                if (i == atual)
                {
                    atual = -1;
                    escalonarProximo();
                }
            }
            else // HIT ou FREE_FRAME
            {
                processos[i].opPendente = NENHUM;
                processos[i].dispositivo = SEM_DISPOSITIVO;
                if (i == atual)
                {
                    processos[i].estado = EXECUTANDO;
                    kill(processos[i].pid, SIGCONT);
                }
                else
                {
                    processos[i].estado = PRONTO;
                }
            }
        }
    }
    mm_print_state();
    kill(pidInter, SIGKILL);
    waitpid(pidInter, NULL, 0);
    // Liberar a memoria compartilhada
    shmdt(processos);
    shmctl(shmid, IPC_RMID, NULL);

    return 0;
}