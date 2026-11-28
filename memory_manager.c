#include <stdio.h>
#include "memory_manager.h"

static PageTableEntry TP[NUM_APPS][NUM_PAGES];
static Frame RAM[NUM_FRAMES];
static int RAM_free[NUM_FRAMES];
static SwapRequest Sw_Queue[NUM_APPS];
static int tamSw;
static int pageFaults[NUM_APPS];
static int pageFaultsSujos[NUM_APPS];

static int (*substitute)(int pid);

//Escolhe o melhor quadro para substituir:
//dono == -1 -> olha qualquer processo (global)
//dono >= 0  -> olha só os quadros daquele processo (local)
static int escolherVitima(int dono)
{
    int melhor = -1;

    for (int i = 0; i < NUM_FRAMES; i++)
    {
        if (RAM_free[i] == 1)
        {
            continue;
        }
        if (dono != -1 && RAM[i].pid != dono)
        {
            continue;
        }
        //Pula quadros em transito (reservados esperando IRQ3)
        if (TP[RAM[i].pid][RAM[i].page].valid == 0)
        {
            continue;
        }

        if (melhor == -1)
        {
            melhor = i;
        }
        else
        {
            PageTableEntry *atual = &TP[RAM[i].pid][RAM[i].page];
            PageTableEntry *m     = &TP[RAM[melhor].pid][RAM[melhor].page];

            //Prefere pagina limpa (modifyBit == 0); empate decide pelo menor when
            if (atual->modifyBit < m->modifyBit ||
               (atual->modifyBit == m->modifyBit && atual->when < m->when))
            {
                melhor = i;
            }
        }
    }

    return melhor;
}

static int local_substitute(int pid)
{
    int frame = escolherVitima(pid);
    if (frame == -1)
    {
        //Fallback: se o processo nao tem nenhum quadro na RAM, usa politica global
        frame = escolherVitima(-1);
    }
    return frame;
}

static int global_substitute(int pid)
{
    (void)pid; //nao usa o pid, mas mantem a mesma assinatura do ponteiro
    return escolherVitima(-1);
}

void mm_init(int usarGlobal)
{
    for (int i = 0; i < NUM_APPS; i++)
    {
        for (int j = 0; j < NUM_PAGES; j++)
        {
            TP[i][j].valid = 0;
            TP[i][j].frame = 0;
            TP[i][j].modifyBit = 0;
            TP[i][j].when = 0;
        }
        pageFaults[i] = 0;
        pageFaultsSujos[i] = 0;
    }

    for (int i = 0; i < NUM_FRAMES; i++)
    {
        RAM[i].pid = -1;
        RAM[i].page = -1;
        RAM_free[i] = 1;
    }

    tamSw = 0;
    substitute = usarGlobal ? global_substitute : local_substitute;
}

int mm_access(int pid, int page, char op, int pc)
{
    //HIT: pagina ja esta na RAM
    if (TP[pid][page].valid == 1)
    {
        TP[pid][page].when = pc;
        if (op == 'W')
        {
            TP[pid][page].modifyBit = 1;
        }
        return HIT;
    }

    //Page fault
    pageFaults[pid]++;

    //Procura quadro livre
    for (int i = 0; i < NUM_FRAMES; i++)
    {
        if (RAM_free[i] == 1)
        {
            RAM_free[i] = 0;
            RAM[i].pid = pid;
            RAM[i].page = page;

            TP[pid][page].valid = 1;
            TP[pid][page].frame = i;
            TP[pid][page].when = pc;
            TP[pid][page].modifyBit = (op == 'W') ? 1 : 0;

            return FREE_FRAME;
        }
    }

    //RAM cheia: escolhe vitima e coloca na fila de swap
    int zz = substitute(pid);
    int donoAntigo = RAM[zz].pid;
    int pagAntiga  = RAM[zz].page;
    int suja       = TP[donoAntigo][pagAntiga].modifyBit;

    //Invalida a pagina vitima na TP do dono antigo
    TP[donoAntigo][pagAntiga].valid = 0;

    //Reserva o quadro zz para a pagina nova (valid continua 0 ate a IRQ3)
    RAM[zz].pid = pid;
    RAM[zz].page = page;
    TP[pid][page].frame = zz;

    if (suja)
    {
        pageFaultsSujos[pid]++;
    }

    //Enfileira na Sw_Queue
    Sw_Queue[tamSw].pid     = pid;
    Sw_Queue[tamSw].page    = page;
    Sw_Queue[tamSw].frame   = zz;
    Sw_Queue[tamSw].counter = suja; // 1 se vitima suja (2xIRQ3), 0 se limpa (1xIRQ3)
    Sw_Queue[tamSw].op      = op;
    Sw_Queue[tamSw].pc      = pc;
    tamSw++;

    return PAGE_FAULT;
}

int mm_on_irq3(void)
{
    if (tamSw == 0)
    {
        return -1;
    }

    //Retira o primeiro da fila
    SwapRequest req = Sw_Queue[0];
    for (int i = 0; i < tamSw - 1; i++)
    {
        Sw_Queue[i] = Sw_Queue[i + 1];
    }
    tamSw--;

    //Se a vitima era suja, primeira IRQ3 salva no swap e volta pro fim da fila
    if (req.counter > 0)
    {
        req.counter--;
        Sw_Queue[tamSw++] = req;
        printf("[MM] IRQ3: (A%d, p%d) vitima suja -> voltou para o fim da Sw_Queue\n",
               req.pid + 1, req.page);
        return -1;
    }

    //Paginacao concluida: valida a pagina na TP
    TP[req.pid][req.page].valid     = 1;
    TP[req.pid][req.page].frame     = req.frame;
    TP[req.pid][req.page].when      = req.pc;
    TP[req.pid][req.page].modifyBit = (req.op == 'W') ? 1 : 0;

    return req.pid;
}

void mm_release_process(int pid)
{
    for (int i = 0; i < NUM_FRAMES; i++)
    {
        if (RAM_free[i] == 0 && RAM[i].pid == pid)
        {
            RAM[i].pid = -1;
            RAM[i].page = -1;
            RAM_free[i] = 1;
        }
    }

    for (int j = 0; j < NUM_PAGES; j++)
    {
        TP[pid][j].valid = 0;
    }
}

void mm_print_state(void)
{
    int totalPF = 0, totalSujos = 0;

    printf("\n--- Page Faults ---\n");
    for (int i = 0; i < NUM_APPS; i++)
    {
        printf("A%d: PF=%d (2xIRQ3=%d)\n", i + 1, pageFaults[i], pageFaultsSujos[i]);
        totalPF += pageFaults[i];
        totalSujos += pageFaultsSujos[i];
    }
    printf("Total: PF=%d (2xIRQ3=%d)\n", totalPF, totalSujos);

    printf("\n--- Tabelas de Paginas (entradas validas) ---\n");
    for (int i = 0; i < NUM_APPS; i++)
    {
        printf("TP A%d:", i + 1);
        int temAlguma = 0;
        for (int j = 0; j < NUM_PAGES; j++)
        {
            if (TP[i][j].valid)
            {
                printf(" [p%d->f%d M=%d w=%d]", j, TP[i][j].frame, TP[i][j].modifyBit, TP[i][j].when);
                temAlguma = 1;
            }
        }
        if (!temAlguma)
        {
            printf(" (nenhuma)");
        }
        printf("\n");
    }

    printf("\n--- RAM (32 quadros) ---\n");
    for (int i = 0; i < NUM_FRAMES; i++)
    {
        if (RAM_free[i])
        {
            printf("[%02d] LIVRE  ", i);
        }
        else
        {
            int p = RAM[i].pid;
            int pg = RAM[i].page;
            if (TP[p][pg].valid)
            {
                printf("[%02d] A%d.p%02d(M=%d)  ", i, p + 1, pg, TP[p][pg].modifyBit);
            }
            else
            {
                printf("[%02d] A%d.p%02d(SWAP) ", i, p + 1, pg);
            }
        }
        if ((i + 1) % 4 == 0)
        {
            printf("\n");
        }
    }

    printf("\n--- Sw_Queue ---\n");
    if (tamSw == 0)
    {
        printf("(vazia)\n");
    }
    else
    {
        for (int i = 0; i < tamSw; i++)
        {
            printf("(A%d, p%d, f=%d, c=%d) ",
                   Sw_Queue[i].pid + 1, Sw_Queue[i].page,
                   Sw_Queue[i].frame, Sw_Queue[i].counter);
        }
        printf("\n");
    }
}