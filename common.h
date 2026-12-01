#ifndef COMMON_H
#define COMMON_H

#ifndef MAX
#define MAX 60
#endif
#define NUM_APPS   5
#define NUM_PAGES  16
#define NUM_FRAMES 32

typedef enum {PRONTO, BLOQUEADO, EXECUTANDO, TERMINADO} Estado;
typedef enum {NENHUM, LEITURA, ESCRITA, EXECUCAO} OpPendente;
typedef enum {SEM_DISPOSITIVO, D1, D2, SWAP} Dispositivo;

typedef struct Processo
{
    int pid;
    int pc;
    int mem; // última página acessada (contexto)
    Estado estado;
    OpPendente opPendente;
    Dispositivo dispositivo; // onde está bloqueado
    int acessosLeitura;
    int acessosEscrita;
    int acessosD1;
    int acessosD2;
    int acessosSwap; // page faults que precisaram ir ao swap (RAM cheia)
} Processo;

#endif