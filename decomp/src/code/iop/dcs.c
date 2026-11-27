/* code\iop\dcs.c, the whole file: the sound command handler
 * (IOPHandleAudioRequest) and the worker that runs the commands it queues
 * (the PDB's remoteSifSetSreg, _raw2wav, _raw2ads, IOPInitSound,
 * StartWorkThread and worker_kick are not in the image). IOPHandleAudioRequest
 * ends at 0xB090E, where err.c's 1-byte ErrorDie and Assert follow
 * unaligned; cc.py trims the compiled padding to the splits end. */
#include <string.h>
#include "iop/bank.h"

/* The file's .bss (PDB .data 0x8FA1C.., at +0x116218), from 0x1A5C34 (cc.py
 * lowers the section's alignment to fit the start). The statics have to be
 * real statics: cl then knows nothing else can store to ads or
 * gDcsCommand, which moves loads and stores in IOPHandleAudioRequest. */
static BankInitInfo bankInfo = {0};
static unsigned char sWorkerThreadCreated = 0;
static unsigned int gDcsCommand = 0;
static ADS *ads = 0;
static FILEBUF_OPEN fileopen = {0};
volatile int gDcsThid = 0; /* unused here; global so cl keeps its slot */
static int mono_forced = 0;

extern unsigned char sTempARAMSimulation[];

/* Communal globals with no name yet: the stream-playing flag (also
 * written by AdsStart), the worker's done flag and BankLoad's result. */
extern int lbl_00BDFB40;
extern int lbl_00BDF720;
extern int lbl_00BDFB80;
/* Communal buffers: the formalised stream path and the raw path copied
 * from the request. The stream's voice buffers sit at the end of the
 * simulated SPU RAM, past the 0x9DC100 bytes given to the banks. */
extern char lbl_001A8300[];
extern char lbl_00B88400[];
#define ADS_SPU_BUF (sTempARAMSimulation + 0x9DC100)

extern char lbl_00131120[]; /* "D:\\" */
extern char lbl_00131124[]; /* "DCSERROR: " */
extern char lbl_00131130[]; /* "Ads HARD shutdown
" */

int printf(const char *fmt, ...);
int pool_init(int overhead);
void BankCancelLoad(void);
int BankInfo(int bank, int *first, int *n);
void BankQueryMem(int *spu, int *iop, int *ee);
int BankPlay(int n, int volpan, int pri);
void VoiceVolume(int voice_mask, int vol);
void VoicePan(int voice_mask, short pan);
void VoiceStop(int voice_mask);
void skew_correct(unsigned int arg);
int BankUnload(int bank);
int BankUnloadTop(void);
int BankUnloadAll(void);
int BankInit(BankInitInfo *info);
int BankLoad(FILEBUF_OPEN *fileopen, unsigned char *addrEE);
int AdsInit(unsigned char *addrSpu, int sizeBlock, int nBlocks);
ADS *AdsNew(int sizeBuf);
int AdsOpen(ADS *ads, FILEBUF_OPEN *fileopen);
void AdsSetVolume(ADS *ads, unsigned int vol);
void AdsSetVolumeDirect(ADS *ads, unsigned int vol);
void AdsSetMode(ADS *ads, int mode);
int AdsGetMode(ADS *ads);
int AdsStart(ADS *ads);
int AdsStop(ADS *ads);
int AdsGetStatus(ADS *ads);
int AdsPutBuffer(ADS *ads, unsigned char *src, unsigned int size, int local);
void AdsClose(ADS *ads);
int AdsDelete(ADS *ads);
int AdsPreLoad(ADS *ads);

static void fnameFormalize(char *formal, char *raw)
{
    memcpy(formal, lbl_00131120, 4);
    strcat(formal, raw);
}

static int InitSpuParams(void)
{
    int core;

    for (core = 0; core < 2; core++) {
        sceSdSetParam(core | 0x980, 0x3FFF);
        sceSdSetParam(core | 0xA80, 0x3FFF);
    }
    return 1;
}

int _streamStop(ADS *ads)
{
    int i = 0;

    AdsStop(ads);
    while (AdsGetStatus(ads) == 0x1000) {
        DelayThread(1000);
        if (++i > 500) {
            printf(lbl_00131124);
            printf(lbl_00131130);
            AudioEndGame();
            return i;
        }
    }
    return 0;
}

void IOPWorkerThread(void)
{
    int ret;

    if (!sWorkerThreadCreated)
        return;
    switch (gDcsCommand) {
    case 1:
    case 0x13:
        BankUnloadAll();
        BankInit(&bankInfo);
        if (ads) {
            AdsSetVolumeDirect(ads, 0);
            _streamStop(ads);
            AdsClose(ads);
            AdsDelete(ads);
            ads = NULL;
        }
        InitSpuParams();
        lbl_00BDFB40 = 0;
        gDcsCommand = 0;
        lbl_00BDF720 = 1;
        return;
    case 4:
        ret = BankLoad(&fileopen, NULL);
        lbl_00BDFB80 = ret;
        if (ret > -2) {
            gDcsCommand = 0;
            lbl_00BDF720 = 1;
            return;
        }
        break;
    case 8:
        if (AdsPreLoad(ads) < 0) {
            AdsClose(ads);
            AdsDelete(ads);
            ads = NULL;
            gDcsCommand = 0;
            return;
        }
        break;
    case 0xC:
        if (ads) {
            _streamStop(ads);
            AdsClose(ads);
            AdsDelete(ads);
            ads = NULL;
        }
        lbl_00BDFB40 = 0;
        break;
    }
    gDcsCommand = 0;
}

void IOPstart(void)
{
    sWorkerThreadCreated = 1;
    InitSpuParams();
    pool_init(0x2000);
    bankInfo.addrSPU = sTempARAMSimulation;
    bankInfo.sizeSPU = 0x9DC100;
    bankInfo.addrEE = NULL;
    bankInfo.padPools = 0;
}

/* A request volume (0..256 of 0x1FFF) in both halves of AdsSetVolume's
 * word. */
#define ADS_VOL(v) ((int)(v) * 0x1FFF / 256)

/* An EE address in a request word. The EE side (dcs_ps2.c's aud_load_bank
 * and aud_stream_set_file) stores rpc_string's address in the 32-bit
 * Args[0]. On a 64-bit build that word holds only the low half, so the
 * name buffer is recognised by it and other values are taken as they are
 * (the game sends no other pointer through these commands). */
#if defined(__LP64__) || defined(_WIN64)
#include <stdint.h>
extern char rpc_string[];
static void *rpcAddr(unsigned int a)
{
    if (a == (unsigned int)(uintptr_t)rpc_string)
        return rpc_string;
    return (void *)(uintptr_t)a;
}
#define RPC_ADDR(a) rpcAddr(a)
#else
#define RPC_ADDR(a) ((void *)(a))
#endif

void IOPHandleAudioRequest(unsigned int command, unsigned int *Args, unsigned int *Rets)
{
    int n;
    int vol;
    int voice;
    unsigned int i;
    unsigned int *r;
    unsigned int cmd;

    memset(Rets, 0, 0x20);
    switch (command) {
    case 0x13:
        bankInfo.addrEE = (unsigned char *)RPC_ADDR(Args[0]);
        bankInfo.padPools = Args[2];
        bankInfo.duckScale = Args[3];
    case 1:
        BankCancelLoad();
        gDcsCommand = command;
        IOPWorkerThread();
        return;
    case 0x19:
        BankQueryMem((int *)&Rets[5], (int *)&Rets[4], (int *)&Rets[3]);
        Rets[2] = bankInfo.sizeSPU - Rets[5];
        Rets[1] = 0;
        return;
    case 3:
        mono_forced = Args[0] == 0;
        if (ads) {
            n = AdsGetMode(ads) & 0xFF0F;
            if (mono_forced)
                n |= 0x10;
            AdsSetMode(ads, n);
        }
        return;
    case 0x12:
        InitSpuParams();
        return;
    case 4:
        n = Args[1];
        if (n >= 0xF0)
            n = 0xF0;
        memcpy(lbl_00B88400, RPC_ADDR(Args[0]), n);
        fnameFormalize(lbl_001A8300, lbl_00B88400);
        fileopen.pathname = lbl_001A8300;
        fileopen.start = Args[2];
        fileopen.length = Args[3];
        gDcsCommand = command;
        Rets[0] = 0;
        Rets[1] = 1;
        lbl_00BDF720 = -1;
        IOPWorkerThread();
        return;
    case 7:
        Rets[0] = BankInfo(Args[0], (int *)&Rets[1], (int *)&Rets[2]) ? 0 : -1;
        return;
    case 0x18:
        BankUnload(Args[0]);
        return;
    case 5:
        BankUnloadTop();
        return;
    case 6:
        BankUnloadAll();
        BankInit(&bankInfo);
        return;
    case 0x11:
        i = 0;
        Rets[0] = i;
        r = &Rets[2];
        for (; i < 0x20;) {
            cmd = Args[i];
            if (cmd == 0)
                return;
            switch (cmd) {
            case 0x55AA:
            case 0x55AD:
            case 0x55D3:
                i += 2;
                break;
            case 0x55AB:
                i++;
                if ((Args[i] & 0xFFFF0000) == 0xFFFF0000) {
                    ((short *)&Args[i])[1] = 0;
                    vol = ADS_VOL(Args[i]);
                    AdsSetVolume(ads, vol << 16 | vol);
                } else {
                    VoiceVolume((int)Args[i] >> 16, Args[i] & 0xFFFF);
                }
                i++;
                break;
            case 0x55AC:
                i++;
                if (mono_forced)
                    VoicePan(((short *)&Args[i])[1], 0x7F);
                else
                    VoicePan(((short *)&Args[i])[1], ((unsigned short *)&Args[i])[0]);
                i++;
                break;
            case 0x55AE:
                i++;
                VoiceStop(((short *)&Args[i])[1]);
                i++;
                break;
            case 0x55AF:
                i++;
                skew_correct(Args[i]);
                i++;
                break;
            default:
                if (mono_forced)
                    ((short *)&Args[i + 1])[0] = 0x7F;
                voice = BankPlay(cmd, Args[i + 1], Args[i + 2]);
                r[0] = 0;
                if (voice >= 0) {
                    r[-1] = 0;
                    r[1] = 1 << voice << 16;
                } else {
                    r[-1] = -2;
                    r[1] = 0;
                }
                r += 3;
                i += 3;
                Rets[0]++;
                break;
            }
        }
        return;
    case 0xD:
        VoiceStop(0xFFFFFF);
        return;
    case 8:
        n = Args[1];
        if (n >= 0xF0)
            n = 0xF0;
        memcpy(lbl_00B88400, RPC_ADDR(Args[0]), n);
        fnameFormalize(lbl_001A8300, lbl_00B88400);
        fileopen.pathname = lbl_001A8300;
        fileopen.start = Args[2];
        fileopen.length = Args[3];
        if (ads == NULL) {
            AdsInit(ADS_SPU_BUF, 0x1F80, 2);
            ads = AdsNew(0x3F000);
            if (ads)
                AdsSetVolume(ads, 0x1FFF1FFF);
            if (ads == NULL) {
                Rets[0] = -4;
                return;
            }
        }
        if (AdsOpen(ads, &fileopen) >= 0) {
            gDcsCommand = command;
            IOPWorkerThread();
            Rets[0] = 0;
            return;
        }
        AdsClose(ads);
        AdsDelete(ads);
        ads = NULL;
        Rets[0] = -5;
        return;
    case 0x16:
        if (ads) {
            Rets[0] = -4;
            return;
        }
        AdsInit(ADS_SPU_BUF, 0x1F80, 2);
        ads = AdsNew(Args[0] * 4);
        if (ads == NULL) {
            Rets[0] = -4;
            return;
        }
        AdsSetVolume(ads, 0x1FFF1FFF);
        fileopen.pathname = NULL;
        Rets[0] = (unsigned int)(intptr_t)FileBufOpen(&fileopen)->hBuf;
        return;
    case 0x17:
        Rets[0] = 0;
        if (ads)
            Rets[0] = AdsPutBuffer(ads, (unsigned char *)RPC_ADDR(Args[0]), Args[1], 0);
        return;
    case 0xA:
        vol = ADS_VOL(Args[0]);
        AdsSetVolume(ads, vol << 16 | vol);
        AdsSetMode(ads, (Args[1] ? 2 : 0) | (mono_forced || !Args[2] ? 0x10 : 0));
        Rets[0] = AdsStart(ads);
        return;
    case 0xC:
        if (ads) {
            AdsSetVolumeDirect(ads, 0);
            gDcsCommand = command;
            IOPWorkerThread();
            n = 0;
        } else {
            n = -2;
        }
        Rets[0] = n;
        return;
    case 9:
        vol = ADS_VOL(Args[0]);
        AdsSetVolume(ads, vol << 16 | vol);
        return;
    }
}
