/* code\iop\bank.c, the voice functions (voiceSetVolPan to sTimerEnable),
 * for the units that include this file: each keeps the functions in its
 * .text range, objfix drops the object's copies of the others (their
 * symbols.txt names lie outside the unit) and calls to them go to the unit
 * that holds them. Compiling every unit from the same source gives the
 * register-argument statics the conventions the original has, and
 * statics.txt exports the statics other units call. bank.c owns the
 * file's .bss. The units in nonmatching.txt hold the functions that do not
 * match yet (docs/matching.md, Parked). */
#include "shared/gdl_static.h"
#include <string.h>
#include "iop/bank.h"

extern int sNumChainLinks;
extern _voice gVoice[0xC];
extern unsigned int i_00159B28;    /* skew_correct's i */
extern unsigned int last_00159B2C; /* skew_correct's last */
extern int sNumChains;
extern Sample gSample[0x800];
extern struct _pool poolSPU;
extern unsigned short sChainStarts[0x800];
extern unsigned int h_00180B50;    /* skew_correct's h */
extern Bank gBank[0x10];
extern unsigned short sChainLinks[0x2800];
extern int gVolDuck;
extern int pitchSkew;
extern int voice_00185BEC;         /* voiceFind's voice */
extern int gVolDuckScale;

/* Communal globals: bankNeedNotify (the voices with a chain still to
 * play; adstream.c's static of that name is another variable) and
 * sTimerEvent. */
extern unsigned int lbl_00B884F0;
#define bankNeedNotify lbl_00B884F0
extern unsigned int lbl_00B884F4;
#define sTimerEvent lbl_00B884F4
/* The pan table: unsigned short[0x100] (.rdata). */
extern unsigned short lbl_00130DD0[0x100];
extern unsigned int lbl_00130D90[0xF]; /* skew_correct's t */

extern void *DirectSoundBuffers[];

typedef struct xbox_adpcmwaveformat_tag {
    unsigned short wFormatTag;
    unsigned short nChannels;
    unsigned int nSamplesPerSec;
    unsigned int nAvgBytesPerSec;
    unsigned short nBlockAlign;
    unsigned short wBitsPerSample;
    unsigned short cbSize;
    unsigned short wSamplesPerBlock;
} XBOXADPCMWAVEFORMAT;

void SetChannelVolume(int voice, int VolL, int VolR);
void pool_touch(struct _pool *pool, struct _memblk *claim);
int spuSetKOFF(int core, int mask);
/* DirectSound's HRESULT and DWORD are 4 bytes: gdl_long32 and gdl_ulong32. */
gdl_long32 __stdcall IDirectSoundBuffer_Play(void *buffer, gdl_ulong32 r1, gdl_ulong32 r2,
                                             gdl_ulong32 flags);
gdl_long32 __stdcall IDirectSoundBuffer_Stop(void *buffer);
gdl_long32 __stdcall IDirectSoundBuffer_SetFormat(void *buffer, void *format);
gdl_long32 __stdcall IDirectSoundBuffer_SetFrequency(void *buffer, gdl_ulong32 freq);
gdl_long32 __stdcall IDirectSoundBuffer_SetBufferData(void *buffer, void *data, gdl_ulong32 size);
gdl_long32 __stdcall IDirectSoundBuffer_GetStatus(void *buffer, gdl_ulong32 *status);
gdl_long32 __stdcall IDirectSoundBuffer_GetCurrentPosition(void *buffer, gdl_ulong32 *play,
                                                           gdl_ulong32 *write);
unsigned int __stdcall timeSetEvent(unsigned int delay, unsigned int resolution,
                                    void (__stdcall *cb)(unsigned int, unsigned int,
                                                         unsigned long, unsigned long,
                                                         unsigned long),
                                    unsigned long user, unsigned int flags);
unsigned int __stdcall timeKillEvent(unsigned int id);

/* Folded fakelib stubs: libsd's volume registers and the key-off notify. */
#define sdSetVol ((int (*)(int, int))AudioEndGame)
#define sdVoiceOff ((int (*)(int))sceGsSyncV)

int BankPlay(int n, int volpan, int pri);
GDL_STATIC int voicePlayNextSample(int voice);
GDL_STATIC void sTimerEnable(unsigned char Enable);

extern int sample_z;
extern int gPadPools;
extern int iFixup;
extern int bank_z;
extern int gCancelLoad;
extern int iSampleFree;

int printf(const char *fmt, ...);
void *malloc(unsigned int size);
void free(void *p);
void AudioEndGame(void);
gdl_long32 __stdcall IDirectSoundBuffer_SetVolume(void *buffer, gdl_long32 volume);
/* SetMixBinVolumes, folded with SetPitch by the linker */
gdl_long32 __stdcall IDirectSoundBuffer_SetPitch(void *buffer, void *mixbins);
Bank *bankNew(void);
void PS2ADPCMTo16Bit12KHzPCM(unsigned char *Input, unsigned char *Output, int TotalBytes,
                             int *LoopStart);
int VoiceStop(int voice_mask);
int BankUnload(int bank);

extern char lbl_0013097C[];
extern char lbl_00130984[];
extern char lbl_0013098C[];
extern char lbl_00130998[];
extern char lbl_001309B4[];
extern char lbl_001309BC[];
extern char lbl_001309C4[];
extern char lbl_001309D0[];
extern char lbl_001309EC[];
extern char lbl_001309F4[];
extern char lbl_00130A24[];
extern char lbl_00130A30[];
extern char lbl_00130A48[];
extern char lbl_00130A50[];
extern char lbl_00130A58[];
extern char lbl_00130A64[];
extern char lbl_00130A80[];
extern char lbl_00130A8C[];
extern char lbl_00130ABC[];
extern char lbl_00130AC8[];
extern char lbl_00130AE8[];
extern char lbl_00130AF4[];
extern char lbl_00130B1C[];
extern char lbl_00130B28[];
extern char lbl_00130B40[];
extern char lbl_00130B4C[];
extern char lbl_00130B6C[];
extern char lbl_00130B78[];
extern char lbl_00130B98[];
extern char lbl_00130BA4[];
extern char lbl_00130BC4[];
extern char lbl_00130BD0[];
extern char lbl_00130BF8[];
extern char lbl_00130C04[];
extern char lbl_00130C20[];
extern char lbl_00130C2C[];
extern char lbl_00130C4C[];
extern char lbl_00130C58[];
extern char lbl_00130C78[];
extern char lbl_00130C84[];
extern char lbl_00130CAC[];
extern char lbl_00130CB8[];
extern char lbl_00130CD4[];
extern char lbl_00130CE0[];
extern char lbl_00130D08[];
extern char lbl_00130D14[];
extern char lbl_00130D34[];
extern char lbl_00130D40[];
extern char lbl_00130D64[];
extern char lbl_00130D70[];

/* The byte swap: cl keeps a stack copy of the field for the middle byte. */
static __forceinline unsigned int SwapQ(unsigned int *px)
{
    unsigned int x = *px;

    return x << 24 | (x & 0xff00) << 8 | ((unsigned char *)px)[3] | (x >> 8) & 0xff00;
}
static __forceinline unsigned int SwapD(unsigned int x)
{
    unsigned char *p = (unsigned char *)&x;

    return x << 24 | (x & 0xff00) << 8 | p[2] << 8 | x >> 24;
}
static __forceinline unsigned int SwapU(unsigned int x)
{
    unsigned char c[4];

    *(unsigned int *)c = x;
    return (unsigned int)c[0] << 24 | (unsigned int)c[1] << 16 | (unsigned int)c[2] << 8 | c[3];
}
static __forceinline unsigned int SwapS(unsigned int x, char *s)
{
    *(unsigned int *)s = x;
    return x << 24 | (x & 0xff00) << 8 | (unsigned int)(unsigned char)s[2] << 8 | x >> 24;
}
static __forceinline unsigned int SwapB(unsigned int x)
{
    return x << 24 | (x & 0xff00) << 8 | ((x >> 16) & 0xff) << 8 | x >> 24;
}
#define SWAP32(x) SwapQ(&(x))
#define SWAPM(x) ((x) << 24 | ((x) & 0xff00) << 8 | ((x) >> 8) & 0xff00 | (x) >> 24)

static int VagParseHeader(FileBuf *file, VagHeader *vag, Sample *sample)
{
    char SwapStr[4];
    NGCADPCMHeader ADPCMInfo;
    int err = 0;
    unsigned int id = *(unsigned int *)vag->ID;

    SwapStr[0] = id >> 24;
    SwapStr[1] = id >> 16;
    SwapStr[2] = id >> 8;
    SwapStr[3] = id;
    sample->Pred_Scale = 0;
    if (strncmp(SwapStr, lbl_0013097C, 4) == 0) {
        sample->memSPU.size = sample->size = SwapQ(&vag->dataSize);
        sample->pitchBase = SwapQ(&vag->sampleRate) * 4096 / 48000;
        vag->version = SwapQ(&vag->version);
    } else if (strncmp(SwapStr, lbl_00130984, 4) == 0) {
        sample->memSPU.size = sample->size = vag->dataSize;
        sample->pitchBase = (vag->sampleRate << 12) / 48000;
    } else {
        printf(lbl_0013098C);
        printf(lbl_00130998);
        sample->pitchBase = 0;
        sample->memSPU.size = sample->size = 0;
        err = -1;
    }
    if (vag->version == 0x28) {
        if (FileBufGet(file, (unsigned char *)&ADPCMInfo, 0x60) != 0x60)
            err = -1;
        memcpy(sample->Coefficients, ADPCMInfo.Coefficients, sizeof(sample->Coefficients));
        sample->Pred_Scale = ADPCMInfo.Pred_Scale;
    } else if (vag->version == 0x29) {
        sample->Pred_Scale = 1;
    }
    return err;
}

GDL_STATIC int BankParseHeader(VagBankHeader *bank, int *swap, int *version)
{
    char SwapStr[4];
    int err = 0;
    unsigned int id = *(unsigned int *)bank->ID;

    SwapStr[0] = id >> 24;
    SwapStr[1] = id >> 16;
    SwapStr[2] = id >> 8;
    SwapStr[3] = id;
    if (strncmp(SwapStr, lbl_001309B4, 4) == 0) {
        *swap = 1;
    } else if (strncmp(SwapStr, lbl_001309BC, 4) == 0) {
        *swap = 0;
    } else {
        printf(lbl_001309C4);
        printf(lbl_001309D0);
        err = -1;
    }
    if (err < 0) {
        *swap = 0;
        *version = 0;
    } else {
        *version = bank->version & 0xffff;
        printf(lbl_001309EC);
        printf(lbl_001309F4, (bank->version >> 8) & 0xff, bank->version & 0xff,
               (unsigned int)bank->version >> 24, (bank->version >> 16) & 0xff);
    }
    return err;
}

static int BankReadHeader(FileBuf *file, VagBankHeader *bank)
{
    char SwapStr[4];
    int swap;
    int err = 0;
    unsigned int id;

    if (FileBufGet(file, (unsigned char *)bank, 0x10) != 0x10) {
        printf(lbl_00130A24);
        printf(lbl_00130A30);
        return -1;
    }
    id = *(unsigned int *)bank->ID;
    SwapStr[0] = id >> 24;
    SwapStr[1] = id >> 16;
    SwapStr[2] = id >> 8;
    SwapStr[3] = id;
    if (strncmp(SwapStr, lbl_00130A48, 4) == 0) {
        swap = 1;
        bank->size = SWAP32(bank->size);
        bank->version = SWAP32(bank->version);
        bank->nCall = SWAP32(bank->nCall);
    } else if (strncmp(SwapStr, lbl_00130A50, 4) == 0) {
        swap = 0;
    } else {
        printf(lbl_00130A58);
        printf(lbl_00130A64);
        return -2;
    }
    if (bank->nCall > 0x4ff) {
        printf(lbl_00130A80);
        printf(lbl_00130A8C, bank->nCall);
        return -5;
    }
    switch (bank->version & 0xffff) {
    case 0x100:
        if (bank->nCall << 4 != bank->size) {
            printf(lbl_00130AE8);
            printf(lbl_00130AF4);
            err = -4;
        }
        bank->nVag = -1;
        break;
    case 0x106:
        if (FileBufGet(file, (unsigned char *)&bank->nVag, 4) != 4) {
            printf(lbl_00130ABC);
            printf(lbl_00130AC8);
            return -3;
        }
        if (swap)
            bank->nVag = SWAP32(bank->nVag);
        break;
    default:
        printf(lbl_00130B1C);
        printf(lbl_00130B28);
        return -5;
    }
    return err;
}

static int voiceInUse(int voice)
{
    gdl_ulong32 Status;

    if (gVoice[voice].NextChainIndex >= 0 || gVoice[voice].duck)
        return 1;
    IDirectSoundBuffer_GetStatus(DirectSoundBuffers[voice], &Status);
    return Status;
}

typedef struct _DSMIXBINVOLUMEPAIR {
    gdl_ulong32 dwMixBin;
    gdl_long32 lVolume;
} DSMIXBINVOLUMEPAIR;

typedef struct _DSMIXBINS {
    gdl_ulong32 dwMixBinCount;
    DSMIXBINVOLUMEPAIR *lpMixBinVolumePairs;
} DSMIXBINS;
typedef char DSMIXBINVOLUMEPAIR_size_check[sizeof(DSMIXBINVOLUMEPAIR) == 8 ? 1 : -1];
typedef char DSMIXBINS_size_check[sizeof(DSMIXBINS) == (sizeof(void *) == 4 ? 8 : 0x10) ? 1 : -1];

double log(double x);

void SetChannelVolume(int voice, int VolL, int VolR)
{
    DSMIXBINS MixBins;
    DSMIXBINVOLUMEPAIR MixBinVolumes[2];

    MixBins.dwMixBinCount = 2;
    MixBins.lpMixBinVolumePairs = MixBinVolumes;
    MixBinVolumes[0].dwMixBin = 0;
    MixBinVolumes[1].dwMixBin = 1;
    if (VolL == 0x3fff)
        MixBinVolumes[0].lVolume = 0;
    else if (VolL == 0)
        MixBinVolumes[0].lVolume = -10000;
    else
        MixBinVolumes[0].lVolume = (long)(log(VolL * (1.0 / 0x3fff)) / log(2.0) * 300.0);
    if (VolR == VolL)
        MixBinVolumes[1].lVolume = MixBinVolumes[0].lVolume;
    else if (VolR == 0x3fff)
        MixBinVolumes[1].lVolume = 0;
    else if (VolR == 0)
        MixBinVolumes[1].lVolume = -10000;
    else
        MixBinVolumes[1].lVolume = (long)(log(VolR * (1.0 / 0x3fff)) / log(2.0) * 300.0);
    IDirectSoundBuffer_SetVolume(DirectSoundBuffers[voice], 0);
    IDirectSoundBuffer_SetPitch(DirectSoundBuffers[voice], &MixBins);
}

GDL_STATIC int sampleInUse(Sample *sample)
{
    int i;
    int ret = 0;

    for (i = 0; i < 0xC; i++) {
        if (voiceInUse(i) && gVoice[i].sample == sample) {
            ret = 1;
            break;
        }
    }
    return ret;
}

static __forceinline int sampleAlloc(void)
{
    if (iSampleFree >= 0x800)
        return -1;
    while (gSample[iSampleFree].pitchBase) {
        if (++iSampleFree >= 0x800)
            return -1;
    }
    return iSampleFree;
}

/* cl would inline it into readVags; the original calls it. */
#pragma auto_inline(off)
GDL_STATIC int sampleFree(int i)
{
    if (i >= 0 && i < 0x800) {
        Sample *sample = &gSample[i];

        if (sample->pitchBase) {
            if (sample->memSPU.addr)
                pool_free(&poolSPU, &sample->memSPU);
            sample->pitchBase = 0;
            sample->Pred_Scale = 0;
        }
        if (iSampleFree > i)
            iSampleFree = i;
    }
    return 0;
}
#pragma auto_inline(on)

GDL_STATIC int sampleSpuToEE(struct _memblk *blkSPU, void *data)
{
    struct _memblk *blkEE = blkSPU + 1;

    if (sampleInUse((Sample *)blkSPU))
        return -1;
    if ((unsigned int)BytesFree() < ((blkSPU->size + 0x3f) & ~0x3f))
        return -2;
    blkEE->addr = AllocHiMem((blkSPU->size + 0x3f) & ~0x3f);
    blkEE->size = (blkSPU->size + 0x3f) & ~0x3f;
    blkEE->prev = blkEE;
    blkEE->next = blkEE;
    memcpy(blkEE->addr, blkSPU->addr, blkSPU->size);
    return 0;
}

static int sampleEEToSpu(struct _memblk *blkEE, void *data)
{
    if (data)
        pool_alloc_at(&poolSPU, blkEE - 1, blkEE->size, data);
    else
        pool_alloc(&poolSPU, blkEE - 1, blkEE->size);
    if (!blkEE[-1].addr)
        return -2;
    memcpy(blkEE[-1].addr, blkEE->addr, blkEE->size);
    return 0;
}

static int sampleSpuToSpu(struct _memblk *blkSPU, unsigned char *addr)
{
    struct _memblk *blkEE = blkSPU + 1;
    int ret;

    sampleSpuToEE(blkSPU, 0);
    pool_free(&poolSPU, blkSPU);
    ret = sampleEEToSpu(blkEE, addr);
    blkEE->addr = 0;
    blkEE->size = 0;
    FreeHiMem();
    return ret;
}

GDL_STATIC int callFixup(int iBase, int delta)
{
    int i;

    for (i = iFixup; i < sNumChainLinks; i++) {
        int n = sChainLinks[i] & 0xfff;

        if (n >= iBase) {
            if (n + delta > 0xfff) {
                printf(lbl_00130B40);
                printf(lbl_00130B4C);
                delta = 0;
            }
            if (!delta)
                sChainLinks[i] |= 0xfff;
            else
                sChainLinks[i] += delta;
        }
        if (sChainLinks[i] & 0x8000)
            i += 3;
    }
    return 0;
}

static int readCalls(FileBuf *file, VagBankHeader *hdr)
{
    int err = 1;
    int swap;
    int version;
    int nCall;
    unsigned short *callwordEnd;
    unsigned short *link;

    if (BankParseHeader(hdr, &swap, &version) < 0)
        goto bail_readCall;
    err = 0;
    nCall = hdr->nCall;
    link = &sChainLinks[sNumChainLinks];
    if (version != 0x100) {
        int i;

        if (hdr->size != FileBufGet(file, (unsigned char *)link, hdr->size)) {
            printf(lbl_00130C20);
            printf(lbl_00130C2C);
            err = 1;
            goto bail_readCall;
        }
        callwordEnd = &sChainLinks[sNumChainLinks + hdr->size / 2];
        if (swap) {
            for (i = hdr->size / 2 - 1; i >= 0; i--)
                link[i] = ((unsigned char *)&link[i])[0] << 8 | ((unsigned char *)&link[i])[1];
        }
        while (nCall--) {
            if (sNumChains >= 0x800) {
                printf(lbl_00130C4C);
                printf(lbl_00130C58);
                goto bail_readCall;
            }
            sChainStarts[sNumChains] = sNumChainLinks;
            do {
                if (sNumChainLinks >= 0x27fd) {
                    printf(lbl_00130C78);
                    printf(lbl_00130C84);
                    goto bail_readCall;
                }
                if (link > callwordEnd) {
                    printf(lbl_00130CAC);
                    printf(lbl_00130CB8);
                    goto bail_readCall;
                }
                sNumChainLinks++;
            } while (!(*link++ & 0x8000));
            sNumChainLinks += 3;
            link += 3;
            sNumChains++;
        }
    } else {
        unsigned int *callword = (unsigned int *)((uintptr_t)link & 3 ? link + 1 : link);

        if (hdr->size != FileBufGet(file, (unsigned char *)callword, hdr->size)) {
            printf(lbl_00130B6C);
            printf(lbl_00130B78);
            err = 1;
            goto bail_readCall;
        }
        callwordEnd = &sChainLinks[sNumChainLinks + hdr->size / 4];
        while (nCall--) {
            if (sNumChains >= 0x800) {
                printf(lbl_00130B98);
                printf(lbl_00130BA4);
                goto bail_readCall;
            }
            sChainStarts[sNumChains] = sNumChainLinks;
            if (sNumChainLinks > 0x27fc) {
                printf(lbl_00130BC4);
                printf(lbl_00130BD0);
                goto bail_readCall;
            }
            if (link > callwordEnd) {
                printf(lbl_00130BF8);
                printf(lbl_00130C04);
                goto bail_readCall;
            }
            if (swap) {
                callword[0] = SwapD(callword[0]);
                callword[1] = SwapD(callword[1]);
                callword[2] = SwapD(callword[2]);
                callword[3] = SwapD(callword[3]);
            }
            *link++ = callword[0] | 0x8000;
            *link++ = callword[1];
            *link++ = callword[3];
            *link++ = callword[2] ? 0x807f : 0x7f;
            callword += 4;
            sNumChainLinks += 4;
            sNumChains++;
        }
    }
    if (link != callwordEnd) {
        printf(lbl_00130CD4);
        printf(lbl_00130CE0);
    }
bail_readCall:
    return err;
}

GDL_STATIC void voiceSetVolPan(int voice)
{
    _voice *v = &gVoice[voice];
    int vol = v->vol;
    unsigned short volL;
    unsigned short volR;
    int sclL;
    int sclR;
    int pan;
    int l;
    int r;

    if (vol < 0)
        vol = 0;
    volL = volR = vol * 0x3FFF / 0xFF;
    if (volL > 0x3FFF) {
        volR = volL * 2 - 0x3FFF;
        volL = 0x3FFF;
        if (volR > volL) {
            volL = volR;
            volR = 0x3FFF;
        }
    }
    pan = v->pan;
    switch ((pan >> 8) & 3) {
    case 0:
        sclL = lbl_00130DD0[0xFF - (pan & 0xFF)];
        sclR = lbl_00130DD0[pan & 0xFF];
        break;
    case 1:
        sclL = -lbl_00130DD0[pan & 0xFF];
        sclR = lbl_00130DD0[0xFF - (pan & 0xFF)];
        break;
    case 2:
        sclL = -lbl_00130DD0[0xFF - (pan & 0xFF)];
        sclR = -lbl_00130DD0[pan & 0xFF];
        break;
    case 3:
        sclL = lbl_00130DD0[pan & 0xFF];
        sclR = -lbl_00130DD0[0xFF - (pan & 0xFF)];
        break;
    }
    l = (volL * sclL >> 14) & 0x3FFF;
    r = (volR * sclR >> 14) & 0x3FFF;
    sdSetVol(voice, l);
    sdSetVol(voice | 0x100, r);
    SetChannelVolume(voice, (unsigned short)l, (unsigned short)r);
}

GDL_STATIC int samplePlayOnVoice(int voice)
{
    float freq;
    Sample *sample = gVoice[voice].sample;

    voiceSetVolPan(voice);
    if (sample->Pred_Scale)
        freq = (float)((sample->pitchBase << pitchSkew) * 48000 >> 12);
    else
        freq = (float)((sample->pitchBase << pitchSkew) * 12000 >> 12);
    sTimerEnable(1);
    IDirectSoundBuffer_SetFrequency(DirectSoundBuffers[voice], (unsigned long)freq);
    IDirectSoundBuffer_Play(DirectSoundBuffers[voice], 0, 0, 2);
    return 1;
}

GDL_STATIC int voiceDuck(int duck)
{
    int i;
    int d;

    d = gVolDuckScale * duck >> 8;
    gVolDuck += d;
    for (i = 0; i < 0xC; i++) {
        if (voiceInUse(i)) {
            gVoice[i].vol -= d;
            voiceSetVolPan(i);
        }
    }
    return 0;
}

GDL_STATIC int voicePlayNextSample(int voice)
{
    int i = gVoice[voice].NextChainIndex;
    int link;
    Sample *sample;

    gVoice[voice].NextChainIndex = -1;
    if (i < 0) {
        if (gVoice[voice].duck)
            voiceDuck(-gVoice[voice].duck);
        gVoice[voice].duck = 0;
        return 0;
    }
    link = sChainLinks[i];
    sample = &gSample[link & 0xFFF];
    {
    XBOXADPCMWAVEFORMAT wfx;

    memset(&wfx, 0, sizeof(wfx));
    gVoice[voice].sample = sample;
    wfx.nChannels = 1;
    if (sample->Pred_Scale) {
        wfx.wFormatTag = 0x69;
        wfx.nSamplesPerSec = 48000;
        wfx.wBitsPerSample = 4;
        wfx.nBlockAlign = 0x24;
        wfx.cbSize = 2;
        wfx.nAvgBytesPerSec = 0x6978;
        wfx.wSamplesPerBlock = 0x40;
    } else {
        wfx.wFormatTag = 1;
        wfx.nSamplesPerSec = 12000;
        wfx.wBitsPerSample = 16;
        wfx.nBlockAlign = 2;
        wfx.cbSize = 0;
        wfx.nAvgBytesPerSec = 24000;
    }
    IDirectSoundBuffer_SetFormat(DirectSoundBuffers[voice], &wfx);
    }
    IDirectSoundBuffer_SetBufferData(DirectSoundBuffers[voice], sample->memSPU.addr, sample->size);
    if (samplePlayOnVoice(voice)) {
        pool_touch(&poolSPU, &sample->memSPU);
        if (link & 0x2000) {
            while (!(sChainLinks[i] & 0x4000))
                i--;
        } else if (link & 0x8000) {
            i = -1;
        } else {
            i++;
        }
        gVoice[voice].NextChainIndex = i;
        if (i >= 0 || gVoice[voice].duck > 0)
            bankNeedNotify |= 1 << voice;
    }
    return 0;
}

GDL_STATIC int voiceFind(int pri)
{
    int start;
    int found = -1;
    int best = -1;
    int steal = 1;

    start = voice_00185BEC;

    do {
        if (!voiceInUse(voice_00185BEC)) {
            found = voice_00185BEC;
            steal = 0;
            break;
        }
        if (best < gVoice[voice_00185BEC].pri) {
            best = gVoice[voice_00185BEC].pri;
            if (best <= pri)
                found = voice_00185BEC;
        }
        if (++voice_00185BEC >= 0xC)
            voice_00185BEC = 0;
    } while (voice_00185BEC != start);
    if (found >= 0 && steal) {
        sdVoiceOff(found);
        bankNeedNotify &= ~(1 << voice_00185BEC);
        if (gVoice[found].duck)
            voiceDuck(-gVoice[found].duck);
    }
    return found;
}

GDL_STATIC void bankPoll(void)
{
    gdl_ulong32 Pos;
    gdl_ulong32 Status;
    gdl_ulong32 WritePos;
    int i;

    for (i = 0; i < 0xC; i++) {
        if (bankNeedNotify & (1 << i)) {
            Sample *sample = gVoice[i].sample;

            IDirectSoundBuffer_GetStatus(DirectSoundBuffers[i], &Status);
            if (Status)
                IDirectSoundBuffer_GetCurrentPosition(DirectSoundBuffers[i], &Pos, &WritePos);
            if (!Status || sample->size - Pos < 0xC0)
                voicePlayNextSample(i);
        }
    }
}

static int readVags(FileBuf *file, VagBankHeader *vbk)
{
    VagHeader hd;
    int err = 0;
    int iSample;
    int size;
    int n;
    int i = 0;
    int LoopStart;
    void *WorkSpace;

    n = vbk->nVag;
    while (n--) {
        Sample *sample;

        if (FileBufGet(file, (unsigned char *)&hd, 0x30) != 0x30)
            break;
        iSample = sampleAlloc();
        if (iSample >= 0) {
            sample = &gSample[iSample];
            if (sample->memSPU.addr || sample->memEE.addr) {
                printf(lbl_00130D08);
                printf(lbl_00130D14, iSample);
                AudioEndGame();
            }
            if (VagParseHeader(file, &hd, sample) >= 0) {
                size = sample->size;
                if (BytesFree() >= (int)((size + 0x3f) & ~0x3f)) {
                    sample->memEE.addr = AllocHiMem((size + 0x3f) & ~0x3f);
                    sample->memEE.size = (size + 0x3f) & ~0x3f;
                    sample->memEE.prev = &sample->memEE;
                    sample->memEE.next = &sample->memEE;
                    memset(sample->memEE.addr, 0, size);
                    if (FileBufGet(file, sample->memEE.addr, size) == size) {
                        if (!sample->Pred_Scale) {
                            WorkSpace = malloc(size);
                            PS2ADPCMTo16Bit12KHzPCM(sample->memEE.addr, WorkSpace, size, &LoopStart);
                            memcpy(sample->memEE.addr, WorkSpace, size);
                            free(WorkSpace);
                            sample->size = size / 16 * 14;
                        }
                        sampleEEToSpu(&sample->memEE, 0);
                        sample->memEE.addr = 0;
                        sample->memEE.size = 0;
                        if (sample_z <= iSample)
                            sample_z = iSample + 1;
                    } else {
                        err = 1;
                    }
                    FreeHiMem();
                    if (!err && !gCancelLoad) {
                        if (iSample != i)
                            callFixup(i, iSample - i);
                        i = iSample + 1;
                        continue;
                    }
                } else {
                    err = 1;
                }
            } else {
                err = 1;
            }
            sampleFree(iSample);
            callFixup(i, 0);
            break;
        } else {
            err = 1;
            break;
        }
    }
    if (n > 0) {
        printf(lbl_00130D34);
        printf(lbl_00130D40, vbk->nVag - n, n);
    }
    return err;
}

int BankPlay(int n, int volpan, int pri)
{
    int SeqCmdIndexStart;
    unsigned short *link;
    int voice = -1;

    SeqCmdIndexStart = gBank[(n >> 12) - 1].i + (n & 0xFFF);
    if (SeqCmdIndexStart > 0 && SeqCmdIndexStart <= sNumChains) {
        for (link = &sChainLinks[sChainStarts[SeqCmdIndexStart - 1]];
             link < &sChainLinks[0x2800]; link++) {
            if (link[0] & 0x8000)
                break;
        }
        voice = voiceFind(pri);
        if (voice >= 0) {
            gVoice[voice].vol = link[1] * (volpan >> 16) / 127 - gVolDuck;
            gVoice[voice].pan = (short)volpan;
            gVoice[voice].pri = link[3] | (pri << 16);
            gVoice[voice].duck = 0;
            gVoice[voice].NextChainIndex = -1;
            if (link[2])
                voiceDuck(link[2]);
            gVoice[voice].duck = link[2];
            gVoice[voice].NextChainIndex = sChainStarts[SeqCmdIndexStart - 1];
            voicePlayNextSample(voice);
        }
    }
    return voice;
}

int VoiceVolume(int voice_mask, int vol)
{
    int voice = 0;

    vol -= gVolDuck;
    for (voice_mask &= 0xFFF; voice_mask; voice_mask >>= 1, voice++) {
        int d = vol - gVoice[voice].vol;

        if ((voice_mask & 1) && d) {
            if (d < -8)
                d = -8;
            else if (d > 8)
                d = 8;
            gVoice[voice].vol += d;
            voiceSetVolPan(voice);
        }
    }
    return 0;
}

int VoicePan(int voice_mask, short pan)
{
    int voice = 0;

    for (voice_mask &= 0xFFF; voice_mask; voice_mask >>= 1, voice++) {
        if (voice_mask & 1) {
            short d = pan - gVoice[voice].pan;

            if (d) {
                if (d > 0x100)
                    d -= 0x200;
                if (d < -0x100)
                    d += 0x200;
                if (d) {
                    if (d < -8)
                        d = -8;
                    else if (d > 8)
                        d = 8;
                    gVoice[voice].pan += d;
                    if (gVoice[voice].pan > 0x1FF)
                        gVoice[voice].pan -= 0x400;
                    if (gVoice[voice].pan < -0x200)
                        gVoice[voice].pan += 0x400;
                    voiceSetVolPan(voice);
                }
            }
        }
    }
    return 0;
}

int VoiceStop(int voice_mask)
{
    int voice = 0;

    voice_mask &= 0xFFF;
    spuSetKOFF(0, voice_mask);
    sdVoiceOff(voice_mask);
    for (; voice_mask; voice_mask >>= 1) {
        if (voice_mask & 1) {
            if (gVoice[voice].duck) {
                voiceDuck(-gVoice[voice].duck);
                gVoice[voice].duck = 0;
            }
            bankNeedNotify &= ~(1 << voice);
            gVoice[voice].NextChainIndex = -1;
            IDirectSoundBuffer_Stop(DirectSoundBuffers[voice]);
        }
        if (++voice >= 0xC)
            break;
    }
    return 0;
}

/* Its static const locals z, m1 and m2 fold into the code; as C statics cl
 * would still emit copies into .rdata, where the asm already has them. */
#define z 0xF
#define m2 0xF0F00000
#define m1 0x0FDC0000

void skew_correct(unsigned int arg)
{
    if (arg != last_00159B2C) {
        h_00180B50 = 0;
        last_00159B2C = arg;
        if (!(arg & m1) && i_00159B28 != z) {
            if ((arg & m2) == lbl_00130D90[i_00159B28])
                i_00159B28++;
            return;
        }
    } else {
        if (++h_00180B50 <= 0xF)
            return;
        if (i_00159B28 == z) {
            pitchSkew = !pitchSkew;
            BankPlay(0x1001, 0x7F7F, 0xFF);
        }
        h_00180B50 = 0;
    }
    i_00159B28 = 0;
}

#undef z
#undef m2
#undef m1

GDL_STATIC void __stdcall sTimerCallback(unsigned int uTimerID, unsigned int uMsg,
                                     unsigned long dwUser, unsigned long dw1, unsigned long dw2)
{
    if (bankNeedNotify & 0xFFF)
        bankPoll();
}

GDL_STATIC void sTimerEnable(unsigned char Enable)
{
    if (Enable) {
        if (!sTimerEvent)
            sTimerEvent = timeSetEvent(20, 1, sTimerCallback, 0, 1);
    } else if (sTimerEvent) {
        unsigned int e = sTimerEvent;

        sTimerEvent = 0;
        timeKillEvent(e);
    }
}

int BankUnload(int bank)
{
    int minCall;
    int minWord;
    int nCall;
    int nWord;
    int maxCall;
    int maxWord;
    int i;
    int ret = 0;

    VoiceStop(0xfff);
    if (gVolDuck) {
        printf(lbl_00130D64);
        printf(lbl_00130D70, gVolDuck);
        gVolDuck = 0;
    }
    if (--bank < 0 || bank >= 0x10)
        return -1;
    nCall = gBank[bank].n;
    if (nCall) {
        minCall = gBank[bank].i;
        maxCall = minCall + nCall;
        minWord = sChainStarts[minCall];
        maxWord = maxCall < sNumChains ? sChainStarts[maxCall] : sNumChainLinks;
        nWord = maxWord - minWord;
        for (i = minWord; i < maxWord; i++) {
            sampleFree(sChainLinks[i] & 0xfff);
            if (sChainLinks[i] & 0x8000)
                i += 3;
        }
        while (sample_z > 0 && !gSample[sample_z - 1].pitchBase)
            sample_z--;
        if (maxWord < sNumChainLinks)
            memmove(&sChainLinks[minWord], &sChainLinks[maxWord],
                    (sNumChainLinks - maxWord) * sizeof(sChainLinks[0]));
        sNumChainLinks -= nWord;
        for (i = maxCall; i < sNumChains; i++)
            sChainStarts[i - nCall] = sChainStarts[i] - nWord;
        sNumChains -= nCall;
        gBank[bank].i = 0;
        gBank[bank].n = 0;
        for (i = 0; i < bank_z; i++) {
            if (gBank[i].i > minCall)
                gBank[i].i -= nCall;
        }
        while (bank_z > 0 && !gBank[bank_z - 1].n)
            bank_z--;
        ret = 1;
    }
    pool_garbage_collect(&poolSPU, sampleSpuToSpu);
    return ret;
}

int BankUnloadTop(void)
{
    return BankUnload(bank_z);
}

int BankUnloadAll(void)
{
    while (bank_z)
        BankUnload(bank_z);
    return 1;
}

int BankLoad(FILEBUF_OPEN *fileopen, unsigned char *addrEE)
{
    VagBankHeader hd;
    FileBuf *file;
    int first = sNumChains;
    int bank = 0;
    int err = 0;

    file = FileBufOpen(fileopen);
    if (file && FileBufStart(file)) {
        FileBufAsync(file, 0);
        err = BankReadHeader(file, &hd);
        if (!err) {
            err = readCalls(file, &hd);
            if (!err) {
                Bank *b = bankNew();

                b->n = sNumChains - first;
                if (!b->n) {
                    err = 1;
                } else {
                    b->i = first;
                    iFixup = sChainStarts[first];
                    bank = b - gBank + 1;
                    err = readVags(file, &hd);
                    if (err)
                        BankUnload(bank);
                }
            }
        }
        FileBufClose(file);
    }
    if (gCancelLoad)
        bank = -2;
    else if (err)
        bank = -1;
    gCancelLoad = 0;
    return bank;
}