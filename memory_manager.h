#ifndef MEMORY_MANAGER_H
#define MEMORY_MANAGER_H
#include "common.h"

#define HIT 0
#define FREE_FRAME 1
#define PAGE_FAULT 2

typedef struct {
    int valid;
    int frame; // índice do quadro em RAM[32]
    int modifyBit;
    int when;
} PageTableEntry;

typedef struct {
    int pid; // processo dono
    int page; // página lógica do dono
} Frame;

typedef struct {
    char op;
    int pc;
    int pid; // processo que gerou o page fault
    int page; // página lógica solicitada
    int frame;
    int counter; 
} SwapRequest;

void mm_init(int usarGlobal);
void mm_release_process(int pid);

int  mm_access(int pid, int page, char op, int pc); // HIT, FREE_FRAME ou PAGE_FAULT
int mm_on_irq3(void);  // trata a cabeça da Sw_Queue
void mm_print_state(void);
 
#endif