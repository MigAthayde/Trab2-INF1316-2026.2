#ifndef MEMORY_MANAGER_H
#define MEMORY_MANAGER_H
#include "common.h"

#define HIT 0
#define FREE_FRAME 1
#define PAGE_FAULT 2

typedef struct {
    int valid;      // 1 = página está na RAM; 0 = não está
    int frame;      // índice do quadro em RAM[32]
    int modifyBit;  // 1 se o acesso que trouxe/atualizou a página foi escrita (W)
    int when;       // PC do processo no acesso mais recente a essa página
    /* TODO: campos extras, ex.: referencedBit para NRU/Segunda Chance */
} PageTableEntry;

typedef struct {
    int pid;   // processo dono (índice 0..4), -1 se livre
    int page;  // página lógica do dono
} Frame;

typedef struct {
    char op;
    int pc;
    int pid;        // processo que gerou o page fault
    int page;       // página lógica solicitada
    int frame;      // quadro destino (zz)
    int counter;    // IRQ3 extras necessários (1 se página vítima suja, 0 se limpa)
} SwapRequest;

void mm_init(int usarGlobal);
void mm_release_process(int pid);

int  mm_access(int pid, int page, char op, int pc); // HIT, FREE_FRAME ou PAGE_FAULT
int mm_on_irq3(void);                              // trata a cabeça da Sw_Queue
void mm_print_state(void);

#endif