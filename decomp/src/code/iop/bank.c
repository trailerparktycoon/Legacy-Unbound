/* code\iop\bank.c, bankNew to BankQueryMem. This unit owns the file's .bss;
 * the rest of the file is asm for now: most of its statics take register
 * arguments, so they can only be built with all their callers in one unit.
 * bankNew is a static that the asm BankLoad calls, so it is global here. */
#include "iop/bank.h"

/* The file's .bss (PDB .data 0x43818.., at +0x116218). External while asm
 * uses them; i, last and h are skew_correct's static locals and voice is
 * voiceFind's. */
int sNumChainLinks = 0;
int sample_z = 0;
_voice gVoice[0xC] = {0};
unsigned int i_00159B28 = 0;
unsigned int last_00159B2C = 0;
int sNumChains = 0;
Sample gSample[0x800] = {0};
int gPadPools = 0;
struct _pool poolSPU = {0};
unsigned short sChainStarts[0x800] = {0};
int iFixup = 0;
int bank_z = 0;
unsigned int h_00180B50 = 0;
Bank gBank[0x10] = {0};
unsigned short sChainLinks[0x2800] = {0};
int gVolDuck = 0;
int gCancelLoad = 0;
int pitchSkew = 0;
unsigned int gIntVoice = 0;
int iSampleFree = 0;
int voice_00185BEC = 0;

extern int gVolDuckScale;

Bank *bankNew(void)
{
    int i;

    for (i = 0; i < 0x10; i++) {
        if (!gBank[i].i && !gBank[i].n)
            break;
    }
    if (bank_z <= i)
        bank_z = i + 1;
    return &gBank[i];
}

/* gVolDuckScale is loaded before the gPadPools store only when cl may
 * assume no aliasing (as it could for the original's statics). */
#pragma optimize("a", on)
int BankInit(BankInitInfo *info)
{
    int i;

    if (info->addrSPU)
        pool_new(&poolSPU, info->addrSPU, info->sizeSPU, 0x40);
    gPadPools = 0;
    gVolDuckScale = info->duckScale;
    gVolDuck = 0;
    gCancelLoad = 0;
    for (i = 0; i < 0xC; i++)
        gVoice[i].NextChainIndex = -1;
    return 0;
}
#pragma optimize("", on)

void BankCancelLoad(void)
{
    gCancelLoad = 1;
}

int BankInfo(int bank, int *first, int *n)
{
    int ret = 1;

    if (bank--) {
        *first = (bank << 12) + 0x1001;
        *n = gBank[bank].n;
    } else {
        *first = 0;
        *n = 0;
        ret = 0;
    }
    return ret;
}

void BankQueryMem(int *spu, int *iop, int *ee)
{
    *spu = pool_available_largest(&poolSPU);
}
