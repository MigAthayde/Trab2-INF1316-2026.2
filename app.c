#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/shm.h>
#include <sys/ipc.h>
#include "common.h"


Processo *processos = NULL;
int indice = 0;

// Funcao de syscall emulada (Etapa 6)
void chamar_syscall(OpPendente op, Dispositivo dx)
{
    // 1. Grava a operacao pendente no PCB da memoria compartilhada
    processos[indice].opPendente = op;

    processos[indice].dispositivo = dx;

    // 2. Notifica o KernelSim via pipe (evento = 10 + indice do processo)
    int evento = 10 + indice;
    write(1, &evento, sizeof(int));

    // 3. Aguarda o KernelSim processar a syscall e liberar (opPendente voltar a NENHUM)
    // O usleep impede que o compilador otimize o laço e evita consumo excessivo de CPU
    while (processos[indice].opPendente != NENHUM)
    {
        usleep(1000);
    }

}

void chamar_access(int mem, OpPendente op)
{
    processos[indice].mem = mem;
    processos[indice].opPendente = op;
    
    int evento = 20 + indice;
    write(1, &evento, sizeof(int));

    while (processos[indice].opPendente != NENHUM)
    {
        usleep(1000);
    }
}

int main(int argc, char *argv[])
{
    if (argc < 3)
    {
        exit(1);
    }

    indice = atoi(argv[1]);
    int shmid = atoi(argv[2]);

    processos = (Processo *)shmat(shmid, NULL, 0);
    if (processos == (void *)-1)
    {
        perror("Erro ao anexar memoria compartilhada com shmat");
        exit(1);
    }

    // Semente aleatoria baseada no PID para garantir sequencias unicas por processo
    srand(getpid());

    int PC = 0;
    int mem = rand() % NUM_PAGES; // Escolhe uma pagina aleatoria para acessar
    chamar_access(mem, (mem % 2) ? LEITURA : ESCRITA);

    // Loop do processo de aplicacao
    while (PC < MAX)
    {
        PC++;
        processos[indice].pc = PC;

        usleep(500000);

        int p = rand() % 100;
        if (p < 30) // 30% de chance de mudar a pagina de memoria acessada
        {
            int novaMem = rand() % NUM_PAGES;
            if (novaMem != mem)
            {
                mem = novaMem;
                chamar_access(mem, (mem % 2) ? LEITURA : ESCRITA);
            }
        }


        // Sorteio de 15% de probabilidade de disparar uma syscall
        int d = rand() % 100;
        if (d < 15)
        {
            Dispositivo dx = (d % 2) ? D1 : D2;
            OpPendente op = (d % 3 == 1) ? LEITURA : (d % 3 == 2) ? ESCRITA : EXECUCAO;
            chamar_syscall(op, dx);
        }
        usleep(500000);
    }

    shmdt(processos);
    return 0;
}