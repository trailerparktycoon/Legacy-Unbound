/* The whole of code\iop\adstream.c. Eight units (adstream.c to adstream.5.c,
 * adstream.7.c to adstream.9.c, which are in nonmatching.txt)
 * include it, each keeping the functions in its .text range: objfix drops
 * the object's copies of the others (their symbols.txt names lie outside
 * the unit) and calls to them go to the unit or asm that holds them.
 * Compiling every unit from the whole file gives the register-argument
 * statics the conventions the original has. adstream.2.c owns the .bss as
 * real statics (ADS_OWN_BSS); the other units see externs. statics.txt
 * exports the statics other units call. AdsParseHeader (adstream.9.c)
 * does not match yet (docs/matching.md, Parked). */
#include <string.h>
#include "iop/iop.h"

/* The file's .bss, in the original's order (0x1598B0 to 0x159A2C). */
/* statics.txt's statics are static only under MSVC, as GDL_STATIC would
 * make them, but spelled out: with shared/gdl_static.h's two macro names in
 * the TU, cl 13.00 swaps two of adsMoveCookedToSpu's stack slots. */
#ifdef ADS_OWN_BSS
#ifdef _MSC_VER
#define BSS(decl) static decl = {0}
#else
#define BSS(decl) decl = {0}
#endif
#define GLOBAL(decl) decl = {0}
#else
#define BSS(decl) extern decl
#define GLOBAL(decl) extern decl
#endif
GLOBAL(unsigned char sSoundLoaded);
BSS(volatile int giADS);
BSS(unsigned int bankNeedNotify);
BSS(unsigned int sShortenedHalfVoiceLoop);
BSS(unsigned int halfVoiceLoop);
BSS(unsigned char *gBuf);
BSS(intptr_t gAddrSpuNext);
BSS(unsigned int sShortenedSizeVoiceLoop);
BSS(ADS gADS[1]);
BSS(unsigned int sizeVoiceLoop);
BSS(intptr_t gAddrSpuTop);
BSS(int gBuf_z);
GLOBAL(unsigned char zeropad[0x10]);
GLOBAL(unsigned int trans_stat); /* a global; type not in the PDB */
/* Communal globals with no name yet: the voices' DirectSound buffers, the
 * stream-playing flag (also cleared by dcs.c's IOPWorkerThread). */
extern void *DirectSoundBuffers[];
extern int lbl_00BDFB40;
#define lbl_00BDF2F4 (DirectSoundBuffers[13]) /* DirectSoundBuffers[13] (0xBDF2F4) */

extern char lbl_001308C0[];
extern char lbl_001308C8[];
extern char lbl_001308D0[];
extern char lbl_001308D8[];
extern char lbl_001308E0[];
extern char lbl_001308E8[];
extern char lbl_00130910[];
extern char lbl_0013091C[];
extern char lbl_00130944[];
extern char lbl_00130950[];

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

int printf(const char *fmt, ...);
void *malloc(unsigned int size);
void free(void *p);
int spuIntEnable(int core, int yes);
void SetChannelVolume(int voice, int VolL, int VolR);
void PS2ADPCMTo16Bit12KHzPCM(unsigned char *Input, unsigned char *Output, int TotalBytes,
                             int *LoopStart);
/* DirectSound's HRESULT and DWORD are 4 bytes: gdl_long32 and gdl_ulong32. */
gdl_long32 __stdcall IDirectSoundBuffer_Play(void *buffer, gdl_ulong32 r1, gdl_ulong32 r2,
                                             gdl_ulong32 flags);
gdl_long32 __stdcall IDirectSoundBuffer_Stop(void *buffer);
gdl_long32 __stdcall IDirectSoundBuffer_SetFormat(void *buffer, void *format);
gdl_long32 __stdcall IDirectSoundBuffer_SetFrequency(void *buffer, gdl_ulong32 freq);
gdl_long32 __stdcall IDirectSoundBuffer_SetBufferData(void *buffer, void *data, gdl_ulong32 size);
gdl_long32 __stdcall IDirectSoundBuffer_GetCurrentPosition(void *buffer, gdl_ulong32 *play,
                                                           gdl_ulong32 *write);

/* The voice transfer call is a folded fakelib stub (return 1). */
#undef sceSdVoiceTrans
#define sceSdVoiceTrans ((int (*)(int, int, int (*)(int, void *), int))sceGsSyncV)

void AdsSetVolumeDirect(ADS *ads, unsigned int vol);
int AdsPreLoad(ADS *ads);
int AdsSpuInt(int voice, void *data);
int AdsThread(void);

static __inline unsigned int Swap32(unsigned int x)
{
    unsigned char *p = (unsigned char *)&x;

    return (unsigned int)p[0] << 24 | (unsigned int)p[1] << 16 | (unsigned int)p[2] << 8 | p[3];
}
/* The byte swap: cl keeps a stack copy of the field for the middle byte and
 * reads the top byte from the field itself, as the original does. */
static __inline unsigned int SwapQ(unsigned int *px)
{
    unsigned int x = *px;

    return x << 24 | (x & 0xff00) << 8 | (x >> 8) & 0xff00 | ((unsigned char *)px)[3];
}
#define SWAP32(x) SwapQ(&(x))

static __inline unsigned int SwapB(unsigned int x)
{
    return x << 24 | (x & 0xff00) << 8 | (x >> 8) & 0xff00 | x >> 24;
}

static __inline unsigned int SwapC(unsigned int x)
{
    return (x >> 24) | ((x >> 8) & 0xff00) | ((x & 0xff00) << 8) | (x << 24);
}
static __inline unsigned int SwapD(unsigned int x)
{
    unsigned char *p = (unsigned char *)&x;

    return x << 24 | (x & 0xff00) << 8 | p[2] << 8 | x >> 24;
}

static __inline unsigned int SwapE(unsigned int x)
{
    unsigned char *p = (unsigned char *)&x;

    return x << 24 | (x & 0xff00) << 8 | (unsigned int)p[2] << 8 | p[3];
}
#define SWAPM(x) ((x) << 24 | ((x) & 0xff00) << 8 | ((x) >> 8) & 0xff00 | (x) >> 24)

static int AdsParseHeader(ADS *ads, AdsHeader *hd, AdsBody *bd)
{
    char SwapStr[4];
    char SwapStr2[4];
    int err = 0;
    unsigned int id = *(unsigned int *)hd->id;
    unsigned int id2 = *(unsigned int *)bd->id;

    SwapStr[0] = id >> 24;
    SwapStr[1] = id >> 16;
    SwapStr[2] = id >> 8;
    SwapStr[3] = id;
    SwapStr2[0] = id2 >> 24;
    SwapStr2[1] = id2 >> 16;
    SwapStr2[2] = id2 >> 8;
    SwapStr2[3] = id2;
    if (strncmp(SwapStr, lbl_001308C0, 4) == 0) {
        if (strncmp(SwapStr2, lbl_001308C8, 4) != 0)
            err = -1;
    } else if (strncmp(SwapStr, lbl_001308D0, 4) == 0 && strncmp(SwapStr2, lbl_001308D8, 4) == 0) {
        hd->size = SWAP32(hd->size);
        hd->format = SWAP32(hd->format);
        hd->rate = SWAP32(hd->rate);
        hd->channels = SWAP32(hd->channels);
        hd->sizeBlock = SWAP32(hd->sizeBlock);
        bd->size = SWAP32(bd->size);
    } else {
        err = -1;
    }
    if (hd->channels != 1 && hd->channels != 2)
        err = -1;
    if (err < 0) {
        hd->size = 0;
        hd->format = 0;
        hd->rate = 0;
        hd->channels = 0;
        hd->sizeBlock = 0;
    }
    if (hd->format == 0x20)
        FileBufGet(ads->file, (unsigned char *)ads->ADPCMInfo,
                   hd->channels * sizeof(ads->ADPCMInfo) / 2);
    return err;
}

#ifdef _MSC_VER
static
#endif
void AdsKeyVoices(ADS *ads, int cmd)
{
    unsigned int i;

    for (i = 0; i < ads->hd.channels; i++) {
        switch (cmd) {
        case SD_S_KON:
            IDirectSoundBuffer_Play(DirectSoundBuffers[ads->voice[i]], 0, 0, 3);
            break;
        case SD_S_KOFF:
            IDirectSoundBuffer_Stop(DirectSoundBuffers[ads->voice[i]]);
            break;
        }
    }
}

int AdsInit(unsigned char *addrSpu, int sizeBlock, int nBlocks)
{
    gAddrSpuNext = (intptr_t)addrSpu;
    gAddrSpuTop = (intptr_t)addrSpu + sizeBlock * nBlocks;
    sizeVoiceLoop = sizeBlock;
    halfVoiceLoop = sizeVoiceLoop / 2;
    sShortenedHalfVoiceLoop = halfVoiceLoop / 16 * 14;
    sShortenedSizeVoiceLoop = sShortenedHalfVoiceLoop * 2;
    return 1;
}

void AdsAllocBuffer(void)
{
    gBuf = AllocMem(0x3F000);
}

ADS *AdsNew(int sizeBuf)
{
    ADS *ads;
    int i;
    int minsize;
    ADS *ret = NULL;

    minsize = sizeVoiceLoop * 4;
    bankNeedNotify &= ~0x2000;
    for (i = 0; i < 1; i++) {
        ads = &gADS[i];
        if (ads->bufRaw == NULL)
            break;
    }
    if (i >= 1 || sizeBuf < minsize)
        goto fail;
    memset(ads, 0, sizeof(ADS));
    if (sizeBuf > gBuf_z) {
        if (gBuf == NULL)
            goto check;
        gBuf_z = sizeBuf;
    }
    ads->bufRaw = gBuf;
check:
    if (ads->bufRaw == NULL)
        goto fail;
    ads->sizeRaw = sizeBuf;
    ads->outRaw = ads->bufRaw;
    ads->nSpu = 0;
    ads->nRaw = 0;
    ads->file = NULL;
    ret = ads;
fail:
    return ret;
}

int AdsDelete(ADS *ads)
{
    int ret = 0;

    if (ads->bufRaw == NULL)
        ret = -1;
    bankNeedNotify &= ~0x2000;
    memset(ads, 0, sizeof(ADS));
    return ret;
}

/* Matches with the .bss as externs only when cl may assume no aliasing,
 * as it could for the original's statics. */
#ifndef ADS_OWN_BSS
#pragma optimize("a", on)
#endif
int AdsOpen(ADS *ads, FILEBUF_OPEN *fileopen)
{
    int ret = -1;

    if (ads->file != NULL) {
        if (FileBufReopen(ads->file, fileopen) >= 0) {
            if (ads->status == 0x2000) {
                ads->status = 0;
                bankNeedNotify &= ~0x2000;
                gAddrSpuNext -= ads->hd.channels * sizeVoiceLoop;
            } else {
                ads->sigSplice++;
            }
            ret = 1;
        }
    } else {
        ads->file = FileBufOpen(fileopen);
        if (ads->file != NULL) {
            FileBufAsync(ads->file, 1);
            ret = 1;
        }
    }
    return ret;
}
#pragma optimize("", on)

/* Matches with the .bss as externs only when cl may assume no aliasing,
 * as it could for the original's statics. */
#ifndef ADS_OWN_BSS
#pragma optimize("a", on)
#endif
void AdsClose(ADS *ads)
{
    if (ads->file != NULL) {
        FileBufClose(ads->file);
        ads->file = NULL;
    }
    ads->sizeRaw += ads->sizeSpu;
    ads->sizeSpu = 0;
    gAddrSpuNext -= ads->hd.channels * sizeVoiceLoop;
}
#pragma optimize("", on)

int AdsStop(ADS *ads)
{
    int ret = -1;

    if (ads->status == 0x1000) {
        ret = 0;
        ads->sigStart = 0;
        ads->sigSplice = 0;
        ads->sigStop++;
    }
    return ret;
}

/* Matches with the .bss as externs only when cl may assume no aliasing,
 * as it could for the original's statics. */
#ifndef ADS_OWN_BSS
#pragma optimize("a", on)
#endif
#ifdef _MSC_VER
static
#endif
void adsAssignVoices(ADS *ads)
{
    int i;
    XBOXADPCMWAVEFORMAT wfx;
    float freq = 0;
    int voice = 0xD;
    intptr_t addr = ads->addrSpu;
    unsigned int size;
    unsigned int pitch;

    for (i = 0; i < ads->hd.channels; i++) {
        unsigned int format = ads->hd.format;

        size = sizeVoiceLoop;
        pitch = (ads->hd.rate << 12) / 48000;
        if (format >= 0x20)
            freq = pitch * 48000 >> 12;
        else
            freq = pitch * 12000 >> 12;
        memset(&wfx, 0, sizeof(wfx));
        wfx.nChannels = 1;
        if (format >= 0x20) {
            wfx.wFormatTag = 0x69;
            wfx.nSamplesPerSec = 48000;
            wfx.wBitsPerSample = 4;
            wfx.nBlockAlign = 0x24;
            wfx.cbSize = 2;
            wfx.nAvgBytesPerSec = 0x6978;
            wfx.wSamplesPerBlock = 0x40;
        } else {
            size = sShortenedSizeVoiceLoop;
            wfx.wFormatTag = 1;
            wfx.nSamplesPerSec = 12000;
            wfx.wBitsPerSample = 16;
            wfx.nBlockAlign = 2;
            wfx.cbSize = 0;
            wfx.nAvgBytesPerSec = 24000;
        }
        IDirectSoundBuffer_SetFormat(DirectSoundBuffers[voice], &wfx);
        IDirectSoundBuffer_SetFrequency(DirectSoundBuffers[voice], (int)freq);
        IDirectSoundBuffer_SetBufferData(DirectSoundBuffers[voice], (void *)addr, size);
        ads->voice[i] = voice;
        voice--;
        addr += sizeVoiceLoop;
    }
}
#pragma optimize("", on)

void AdsSetVolume(ADS *ads, unsigned int vol)
{
    if (ads != NULL) {
        ads->sigVolume = 1;
        ads->volume = vol;
    }
}

/* vol holds the left volume in its high half and the right in its low
 * half; 0x2D40 / 0x4000 is 1/sqrt(2). */
void AdsSetVolumeDirect(ADS *ads, unsigned int vol)
{
    if (ads == NULL)
        return;
    ads->volume = vol;
    if (ads->mode & 0x80)
        return;
    if (ads->hd.channels == 2) {
        if (ads->mode & 0x10) {
            SetChannelVolume(ads->voice[0], (vol >> 16) * 0x2D40 >> 14,
                             (vol >> 16) * 0x2D40 >> 14);
            SetChannelVolume(ads->voice[1], (vol & 0xFFFF) * 0x2D40 >> 14,
                             (vol & 0xFFFF) * 0x2D40 >> 14);
        } else {
            SetChannelVolume(ads->voice[0], vol >> 16, 0);
            SetChannelVolume(ads->voice[1], 0, vol & 0xFFFF);
        }
    } else if (ads->hd.channels == 1) {
        int v = ((vol >> 16) + (vol & 0xFFFF)) / 2;

        v = v * 0x2D40 >> 14;
        SetChannelVolume(ads->voice[0], v, v);
    }
}

void AdsSetMode(ADS *ads, int mode)
{
    if (ads != NULL) {
        ads->mode = (ads->mode & 0xFF00) | mode;
        ads->sigVolume = 1;
    }
}

int AdsGetMode(ADS *ads)
{
    if (ads != NULL)
        return ads->mode;
    return 0;
}

int AdsGetStatus(ADS *ads)
{
    return ads->status;
}

static void AdsMute(ADS *ads, int mute)
{
    if (mute) {
        unsigned int vol = ads->volume;

        AdsSetVolumeDirect(ads, 0);
        ads->volume = vol;
        ads->mode |= 0x80;
    } else {
        ads->mode &= ~0x80;
        AdsSetVolumeDirect(ads, ads->volume);
    }
}

#ifdef _MSC_VER
static
#endif
int adsMoveFileToRaw(ADS *ads)
{
    int eof = ads->nFile == 0;
    int ret = eof;
    int n;

    if (eof) {
        if (ads->sigSplice == 0 && (ads->mode & 2)) {
            if (ads->hd.format == 0x20)
                FileBufSeek(ads->file, ads->hd.channels * sizeof(ads->ADPCMInfo) / 2 + 0x28, 0);
            else
                FileBufSeek(ads->file, 0x28, 0);
            ads->nFile += ads->bd.size;
        }
        return ret;
    }
    if (ads->nRaw > 0) {
#ifdef _MSC_VER
        memcpy(ads->bufRaw, ads->outRaw, ads->nRaw);
#else
        /* The unread tail moves to the front of the buffer, and the two
         * ranges overlap when more than half is left: the original's
         * forward copy is a memmove there, which memcpy doesn't promise. */
        memmove(ads->bufRaw, ads->outRaw, ads->nRaw);
#endif
        if (ads->eofRaw)
            ads->eofRaw = ads->eofRaw - ads->outRaw + ads->bufRaw;
    }
    if (ads->nRaw != ads->sizeRaw - sizeVoiceLoop)
        ret = 0;
    ads->outRaw = ads->bufRaw;
    n = FileBufGet(ads->file, ads->outRaw + ads->nRaw,
                   ads->sizeRaw - ads->nRaw < ads->nFile ? ads->sizeRaw - ads->nRaw : ads->nFile);
    ads->nFile -= n;
    ads->nRaw += n;
    if (ads->nRaw != ads->sizeRaw)
        ret = 0;
    if (ads->nFile == 0)
        ads->eofRaw = ads->outRaw + ads->nRaw;
    return ret;
}

/* Not matching (adstream.7.c is in nonmatching.txt): the original is a
 * while loop. Written as one, our cl matches the loop body, but it keeps
 * sizeRaw, nSpu and nRaw / channels in extra stack temps in the head and
 * the function no longer fits its range; the do-while fits. Registers
 * differ in the head, the 16-byte trim and the tail. */
static int adsMoveRawToCooked(ADS *ads)
{
    int moreRaw;
    const unsigned char *top;
    const int channels = ads->hd.channels > 1 ? ads->hd.channels : 1;
    unsigned char *end;
    int skip;
    int i;
    int n;
    unsigned char *dst;
    unsigned char *dst0;
    const unsigned char *src;
    uintptr_t chunk;

    top = ads->bufRaw + ads->sizeRaw;
    skip = 0;
    dst0 = ads->bufSpu + ads->nSpu;
    chunk = ads->hd.sizeBlock;
    src = ads->outRaw;
    n = ads->nRaw / channels < halfVoiceLoop - ads->nSpu ? ads->nRaw / channels : halfVoiceLoop - ads->nSpu;
    if ((unsigned int)n < halfVoiceLoop && ads->nSpu != halfVoiceLoop)
        src = ads->outRaw;
    if (chunk) {
        n -= (unsigned int)n % chunk;
    } else {
        chunk = (uintptr_t)ads->eofRaw;
        if (chunk) {
            if (src > ads->eofRaw)
                chunk = ads->eofRaw - src + ads->sizeRaw;
            else
                chunk = ads->eofRaw - src;
            if (chunk > (unsigned int)n)
                chunk = n;
        } else {
            chunk = n;
        }
    }
    moreRaw = ads->nRaw / channels - n;
    end = dst0 + n;
    if (dst0 < end) do {
        if (chunk <= 0) {
            n = end - dst0;
            break;
        }
        dst = dst0;
        for (i = 0; i < ads->hd.channels; i++) {
            if (src + chunk > top) {
                int k = top - src;

                memcpy(dst, src, k);
                memcpy(dst + k, ads->bufRaw, chunk - k);
            } else {
                memcpy(dst, src, chunk);
            }
            dst += halfVoiceLoop;
            src += chunk;
            if (src >= top)
                src -= ads->sizeRaw;
        }
        if (ads->eofRaw != src) {
            dst0 += chunk;
        } else {
            ads->eofRaw = NULL;
            if (ads->hd.sizeBlock) {
                skip += chunk;
                if (moreRaw < skip) {
                    end -= chunk;
                    n -= chunk;
                }
            } else {
                unsigned char *p = dst0 + chunk - 15;
                int x = 0;

                while (p > dst0) {
                    p -= 16;
                    x += 16;
                }
                skip += x;
                if (moreRaw < skip) {
                    end -= x;
                    n -= x;
                }
                dst0 = p - 1;
                chunk = end - dst0;
            }
        }
    } while (dst0 < end);
    skip = (skip + n) * channels;
    ads->outRaw += skip;
    ads->nRaw -= skip;
    if (ads->outRaw >= top)
        ads->outRaw -= ads->sizeRaw;
    ads->nSpu += n;
    return n;
}

#ifdef _MSC_VER
static
#endif
int adsMoveCookedToSpu(ADS *ads)
{
    int ch;
    unsigned char *src;
    int xfer;
    unsigned char *dst;
    int LoopStart;
    int ret = 0;
    unsigned char *pcm;

    if (ads->nSpu < halfVoiceLoop && (ads->nFile > 0 || ads->nRaw > 0)) {
        if (ads->status != 0) {
            printf(lbl_00130944);
            printf(lbl_00130950);
            sceSdVoiceTrans(ads->addrSpu + ads->spuHalf * halfVoiceLoop, ads->voice[0], AdsSpuInt, 0);
            bankNeedNotify |= 1 << ads->voice[0];
            AdsMute(ads, 1);
        }
        goto done;
    }
    src = ads->bufSpu;
    if (ads->hd.format >= 0x20)
        dst = (unsigned char *)(ads->addrSpu + ads->spuHalf * halfVoiceLoop);
    else
        dst = (unsigned char *)(ads->addrSpu + ads->spuHalf * sShortenedHalfVoiceLoop);
    xfer = ads->nSpu;
    for (ch = 0; ch < ads->hd.channels; ch++) {
        if (ads->hd.format < 0x20) {
            if (ads->spuHalf == 0)
                src[1] = 6;
            else
                src[ads->nSpu - 0xF] = 3;
            if (ads->nSpu < halfVoiceLoop) {
                xfer += 0x10;
                memset(src + ads->nSpu, 0, 0x10);
            }
            AudioEndGame();
            pcm = malloc(xfer);
            PS2ADPCMTo16Bit12KHzPCM(src, pcm, xfer, &LoopStart);
            memcpy(dst, pcm, xfer);
            free(pcm);
        } else {
            memcpy(dst, src, xfer);
        }
        src += halfVoiceLoop;
        dst += sizeVoiceLoop;
    }
    if (ads->status != 0) {
        if (ads->mode & 0x80)
            AdsMute(ads, 0);
        {
            intptr_t addr = (intptr_t)dst - sizeVoiceLoop;

            if (ads->nSpu < halfVoiceLoop)
                addr += ads->nSpu - 0x10;
            sceSdVoiceTrans(addr, ads->voice[ch - 1], AdsSpuInt, 0);
        }
        bankNeedNotify |= 0x2000;
    }
    ads->nSpu = 0;
    ads->spuHalf = !ads->spuHalf;
    ret = 1;
done:
    return ret;
}

/* Matches with the .bss as externs only when cl may assume no aliasing,
 * as it could for the original's statics. */
#ifndef ADS_OWN_BSS
#pragma optimize("a", on)
#endif
#ifdef _MSC_VER
static
#endif
int adsInitFromHeader(ADS *ads)
{
    int ret = -1;

    if (gAddrSpuNext + ads->hd.channels * sizeVoiceLoop <= (uintptr_t)gAddrSpuTop &&
        sizeVoiceLoop % ads->hd.sizeBlock == 0) {
        ads->addrSpu = gAddrSpuNext;
        gAddrSpuNext += ads->hd.channels * sizeVoiceLoop;
        ads->sizeRaw += ads->sizeSpu;
        ads->sizeSpu = ads->hd.channels * halfVoiceLoop;
        ads->sizeRaw -= ads->sizeSpu;
        ads->bufSpu = ads->bufRaw + ads->sizeRaw;
        adsAssignVoices(ads);
        ret = ads->bd.size;
        ads->nFile += ret;
    }
    return ret;
}
#pragma optimize("", on)

/* Not matching (adstream.8.c is in nonmatching.txt): the original keeps size
 * in esi as well as its argument slot for the whole function, which our cl
 * does not, and every other register choice follows from that. */
int AdsPutBuffer(ADS *ads, unsigned char *src, unsigned int size, int local)
{
    int err = 0;
    int xfer;
    int sent;
    int room;
    unsigned char *top = ads->bufRaw + ads->sizeRaw;
    unsigned char *in = ads->outRaw + ads->nRaw;
    int over;
    unsigned int format;

    if (in > top)
        in -= ads->sizeRaw;
    over = ads->nRaw - ads->sizeRaw + size;
    room = top - in;
    if (size >= (unsigned int)ads->nFile && ads->nFile > 0) {
        printf(lbl_001308E0);
        printf(lbl_001308E8, size - ads->nFile);
        sent = ads->nFile;
        xfer = (sent + 15) & ~15;
    } else {
        if (over > 0)
            size -= over;
        xfer = size & ~15;
        if (over > 0) {
            printf(lbl_00130910);
            printf(lbl_0013091C, size - room);
        }
        sent = size = xfer;
    }
    if (xfer > 0) {
        if (xfer > room) {
            memcpy(in, src, room);
            memcpy(ads->bufRaw, src + room, xfer - room);
        } else {
            memcpy(in, src, xfer);
        }
    }
    ads->nRaw += sent;
    ads->nFile -= sent;
    ads->eofRaw = ads->outRaw + ads->nRaw;
    if (ads->eofRaw > ads->bufRaw + ads->sizeRaw)
        ads->eofRaw -= ads->sizeRaw;
    if (ads->nFile + 0x28 <= 0) {
        unsigned int n;

        ads->nFile += 0x28;
        if (ads->outRaw + 0x28 > top) {
            int k = top - ads->outRaw;

            memcpy(&ads->hd, ads->outRaw, k);
            memcpy((unsigned char *)&ads->hd + k, ads->bufRaw, 0x28 - k);
            ads->outRaw += 0x28 - ads->sizeRaw;
        } else {
            memcpy(&ads->hd, ads->outRaw, 0x28);
            ads->outRaw += 0x28;
        }
        ads->nRaw -= 0x28;
        n = ads->hd.channels * sizeof(ads->ADPCMInfo) / 2;
        ads->nFile += n;
        if (ads->outRaw + n > top) {
            int k = top - ads->outRaw;

            memcpy(ads->ADPCMInfo, ads->outRaw, k);
            memcpy((unsigned char *)ads->ADPCMInfo + k, ads->bufRaw, n - k);
            ads->outRaw += n - ads->sizeRaw;
        } else {
            memcpy(ads->ADPCMInfo, ads->outRaw, n);
            ads->outRaw += n;
        }
        ads->nRaw -= n;
        format = ads->hd.format;
        ads->hd.format = 0x10;
        err = AdsParseHeader(ads, &ads->hd, &ads->bd);
        ads->hd.format = format;
        if (err < 0) {
            size = err;
        } else {
            err = adsInitFromHeader(ads);
            if (err < 0)
                size = err;
        }
    }
    if (sent > 0 && err >= 0) {
        switch (ads->status) {
        case 0:
            if (adsMoveRawToCooked(ads) == 0) {
                adsMoveCookedToSpu(ads);
                adsMoveRawToCooked(ads);
                ads->status = 0x2000;
            }
            break;
        case 0x2000:
            adsMoveRawToCooked(ads);
            break;
        }
    }
    return size;
}

#ifdef _MSC_VER
static
#endif
int adsFeed(ADS *ads)
{
    int ret = 0;
    unsigned char *eof;

    adsMoveCookedToSpu(ads);
    if (ads->file)
        adsMoveFileToRaw(ads);
    eof = ads->eofRaw;
    adsMoveRawToCooked(ads);
    if ((ads->nFile <= 0 && ads->nRaw <= 0) || (eof != NULL && ads->eofRaw == NULL))
        ret = 1;
    if (ads->file && ((ads->file->nBuf + ads->file->nFile) ^ ads->nFile) & ~0xF &&
        (ads->mode & 0x80)) {
        ads->sigStop++;
        ads->nSpu = 0;
    }
    return ret;
}

int AdsPreLoad(ADS *ads)
{
    int ret = -1;

    if (ads->file != NULL) {
        FileBufStart(ads->file);
        if (ads->status == 0x1000) {
            ret = 0;
        } else if (ads->status == 0) {
            sSoundLoaded = 0;
            if (FileBufGet(ads->file, (unsigned char *)&ads->hd, 0x28) == 0x28) {
                ads->nFile = 0;
                if (AdsParseHeader(ads, &ads->hd, &ads->bd) >= 0 && adsInitFromHeader(ads) >= 0) {
                    if (ads->sigSplice == 0)
                        ads->spuHalf = 0;
                    if (ads->nSpu == 0)
                        adsFeed(ads);
                    adsFeed(ads);
                    ads->status = 0x2000;
                    if (ads->sigStart) {
                        giADS = 0xD;
                        AdsThread();
                    }
                    ret = 0;
                }
            }
        }
    }
    return ret;
}

int AdsThread(void)
{
    int voice = giADS;
    ADS *ads = NULL;
    ADS *p;
    int n;
    int i;
    int prev;
    unsigned int k;

    giADS = -1;
    for (n = 0; n < 1; n++) {
        p = &gADS[n];
        for (i = 0; i < 2; i++) {
            if (p->voice[i] == voice) {
                ads = p;
                break;
            }
        }
        if (ads)
            break;
    }
    if (ads == NULL)
        return 0;
    switch (ads->status) {
    case 0x2000:
        prev = spuIntEnable(0, 0);
        if (ads->sigStart) {
            ads->sigStart = 0;
            ads->status = 0x1000;
            if (ads->sigSplice)
                ads->sigSplice = 0;
            else {
                AdsMute(ads, 0);
                AdsKeyVoices(ads, SD_S_KON);
            }
            bankNeedNotify |= 0x2000;
            spuIntEnable(0, 1);
            adsFeed(ads);
            return 0;
        }
        spuIntEnable(0, prev);
        return 0;
    case 0x1000:
        spuIntEnable(0, 0);
        bankNeedNotify &= ~0x2000;
        if (ads->sigVolume) {
            ads->sigVolume = 0;
            AdsSetVolumeDirect(ads, ads->volume);
        }
        if (ads->sigStop) {
            ads->sigStop = 0;
            if (ads->sigSplice) {
                gAddrSpuNext -= ads->hd.channels * sizeVoiceLoop;
                ads->status = 0;
                AdsPreLoad(ads);
                return 0;
            }
            ads->status = 0x2000;
            AdsKeyVoices(ads, SD_S_KOFF);
            AdsMute(ads, 1);
            lbl_00BDFB40 = 0;
            return 0;
        }
        if (ads->sigSplice) {
            ads->nFile = 0;
            ads->nRaw = 0;
        }
        if (adsFeed(ads)) {
            if (ads->sigSplice == 0 && (ads->mode & 2)) {
                lbl_00BDFB40 = 3;
            } else {
                bankNeedNotify &= ~0x2000;
                if (ads->sigSplice == 0)
                    lbl_00BDFB40 = 0;
                ads->sigStop++;
            }
        }
        bankNeedNotify |= 0x2000;
        spuIntEnable(0, 1);
        break;
    }
    return 0;
}

int AdsSpuInt(int voice, void *data)
{
    giADS = voice;
    AdsThread();
    return 1;
}

int AdsStart(ADS *ads)
{
    int ret = 0;

    if (!ads)
        return 0;
    switch (ads->status) {
    case 0:
        ads->sigStart++;
        if (!ads->sigSplice)
            ads->sigStop = 0;
        break;
    case 0x1000:
        if (ads->sigSplice)
            ads->sigStart++;
        ret = -1;
        break;
    case 0x2000:
        ads->sigStart++;
        if (!ads->sigSplice)
            ads->sigStop = 0;
        giADS = 0xD;
        AdsThread();
        break;
    }
    lbl_00BDFB40 = 1;
    return ret;
}

void adsPoll(void)
{
    gdl_ulong32 Pos;
    gdl_ulong32 WritePos;
    int half;

    if (bankNeedNotify & 0x2000) {
        IDirectSoundBuffer_GetCurrentPosition(lbl_00BDF2F4, &Pos, &WritePos);
        if (gADS[0].hd.format >= 0x20)
            half = Pos >= halfVoiceLoop;
        else
            half = Pos >= sShortenedHalfVoiceLoop;
        if (gADS[0].spuHalf != half || gADS[0].sigStop) {
            giADS = 0xD;
            AdsThread();
        }
    }
}
