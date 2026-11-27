/* code\iop\bank.c: sound banks (VAG samples and call chains) on DirectSound
 * voices. The file is split into several units around functions that
 * can't be landed yet; its statics stay external while asm uses them. */
#ifndef IOP_BANK_H
#define IOP_BANK_H

#include "iop/iop.h"

typedef struct VagBankHeader {
    char ID[4];
    int size;
    int version;
    int nCall;
    int nVag;
} VagBankHeader;

typedef struct VagHeader {
    unsigned char ID[4];
    unsigned int version;
    unsigned int ssa;
    unsigned int dataSize;
    unsigned int sampleRate;
    unsigned short volumeLeft;
    unsigned short volumeRight;
    unsigned short pitch;
    unsigned short adsr1;
    unsigned short adsr2;
    unsigned short reserved;
    unsigned char sourcename[0x10];
} VagHeader;

typedef struct Sample {
    struct _memblk memSPU;
    struct _memblk memEE;
    unsigned int pitchBase;
    unsigned int size;
    unsigned short Coefficients[0x10];
    unsigned short Pred_Scale;
} Sample; /* 0x4C */

typedef struct Bank {
    int i;
    int n;
} Bank;

typedef struct _voice {
    short vol;
    short pan;
    unsigned short duck;
    unsigned short unused;
    int pri;
    int NextChainIndex;
    Sample *sample;
} _voice;

typedef struct BankInitInfo {
    unsigned char *addrSPU;
    int sizeSPU;
    char pad[8];
    unsigned char *addrEE;
    char pad1[4];
    int padPools;
    int duckScale;
} BankInitInfo;

#endif
