/* code\game\dcs_ps2.c, whole file (0x3A840-0x3B140, .bss 0x134AB8-
 * 0x134F5C). The game side of the sound RPC: commands are batched in
 * AudioArgBuf and handed to IOPHandleAudioRequest. */
#include <string.h>
#include "shared/gdl_int.h"

struct DcsResp {
    unsigned long handle;            /* 0x00 */
    volatile int status;             /* 0x04 */
    volatile unsigned int response;  /* 0x08 */
    void (*complete)(struct DcsResp *); /* 0x0C */
    void *user;                      /* 0x10 */
    void *user2;                     /* 0x14 */
};

int IOPHandleAudioRequest(unsigned int command, unsigned int *Args, unsigned int *Rets);

/* File statics. block_reent and last are aux_update's and stream_playing's
 * static locals; the others stay external while code\iop refers to them. */
struct DcsResp *_dcsresp = 0;
int block_reent_00134ABC = 0;
int last_00134AC0 = 0;
int disable_iop = 0;
char rpc_string[0x400] = {0};
struct DcsResp *_resp = 0;
struct DcsResp *_mresp[0x20] = {0};
int dbg_disable_streams = 0;
static int _mresp_z = 0;
static int _mbuf_z = 0;

/* Communal (PDB AudioArgBuf 0xC4F660 and AudioRetBuf 0xC4FAA0, +0x70360). */
extern unsigned int AudioArgBuf[0x100];
extern unsigned int AudioRetBuf[0x100];
extern unsigned int AudioRets[8];
extern unsigned int AudioArgs[8];
/* AudioIsStreaming (PDB 0xC4FEA0); code\iop uses it by address. */
extern int lbl_00BDFB40;
#define AudioIsStreaming lbl_00BDFB40

/* AudioIOBusy (PDB 0xC4FA80) and AudioBankLoad (0xC4FEE0); code\iop uses
 * them by address. */
extern int lbl_00BDF720;
#define AudioIOBusy lbl_00BDF720
extern int lbl_00BDFB80;
#define AudioBankLoad lbl_00BDFB80
extern void *DirectSound8;
extern void *DirectSoundBuffers[14];
/* DirectSound library data set once the buffers exist. */
extern int lbl_000DB548;

extern int AuxLevels;

#include "shared/playercontrol.h"

void adsPoll(void);

/* The XDK's DirectSound types (PDB t.txt). DWORD and LONG are 4 bytes in
 * the XDK, so they are gdl_ulong32 and gdl_long32, not long, which LP64
 * hosts widen (hardware run 23 crashed in DirectSoundCreateBuffer when they
 * were long). The XDK packs tWAVEFORMATEX to 0x12 bytes; this copy keeps
 * the original's unpacked 0x14, which has the same field offsets and is
 * only passed by pointer. */
struct tWAVEFORMATEX {
    unsigned short wFormatTag;
    unsigned short nChannels;
    gdl_ulong32 nSamplesPerSec;
    gdl_ulong32 nAvgBytesPerSec;
    unsigned short nBlockAlign;
    unsigned short wBitsPerSample;
    unsigned short cbSize;
};
struct _DSMIXBINVOLUMEPAIR {
    gdl_ulong32 dwMixBin;
    gdl_long32 lVolume;
};
struct _DSMIXBINS {
    gdl_ulong32 dwMixBinCount;
    const struct _DSMIXBINVOLUMEPAIR *lpMixBinVolumePairs;
};
struct _DSBUFFERDESC {
    gdl_ulong32 dwSize;
    gdl_ulong32 dwFlags;
    gdl_ulong32 dwBufferBytes;
    struct tWAVEFORMATEX *lpwfxFormat;
    const struct _DSMIXBINS *lpMixBins;
    gdl_ulong32 dwInputMixBin;
};
typedef char tWAVEFORMATEX_size_check[sizeof(struct tWAVEFORMATEX) == 0x14 ? 1 : -1];
typedef char DSMIXBINVOLUMEPAIR_size_check[sizeof(struct _DSMIXBINVOLUMEPAIR) == 8 ? 1 : -1];
typedef char DSMIXBINS_size_check[sizeof(struct _DSMIXBINS) ==
                                  (sizeof(void *) == 4 ? 8 : 0x10) ? 1 : -1];
typedef char DSBUFFERDESC_size_check[sizeof(struct _DSBUFFERDESC) ==
                                     (sizeof(void *) == 4 ? 0x18 : 0x28) ? 1 : -1];

gdl_long32 __stdcall DirectSoundCreate(void *guid, void **ds, void *outer);
gdl_ulong32 __stdcall IDirectSound_AddRef(void *ds);
gdl_long32 __stdcall IDirectSound_CreateSoundBuffer(void *ds, struct _DSBUFFERDESC *desc,
                                                    void **buf, void *outer);
gdl_ulong32 __stdcall IDirectSoundBuffer_AddRef(void *buf);

int aud_stream_stop(void);
int aud_stop_all_sounds(void);

/* Statics in the original; external while the second run calls them. */
void mput_reset(void)
{
    struct DcsResp *r;
    memset(AudioArgBuf, 0, sizeof(AudioArgBuf));
    _mbuf_z = 0;
    while (_mresp_z > 0) {
        r = _mresp[_mresp_z - 1];
        _mresp[--_mresp_z] = 0;
        r->status = 0;
        r->response = 0;
        r->complete(r);
    }
    memset(AudioRetBuf, 0, sizeof(AudioRetBuf));
    _mresp_z = 0;
}

int mput_flush(void)
{
    int i, n;
    struct DcsResp *r;
    unsigned int *p;
    int ret = 0;
    if (_mbuf_z > 0) {
        AudioArgBuf[_mbuf_z] = 0;
        IOPHandleAudioRequest(0x11, AudioArgBuf, AudioRetBuf);
        n = AudioRetBuf[0];
        _mbuf_z = 0;
        for (i = 0, p = &AudioRetBuf[1]; i < n; i++) {
            r = _mresp[i];
            _mresp[i] = 0;
            r->status = p[1];
            r->response = p[2];
            r->complete(r);
            p += 3;
        }
        _mresp_z = 0;
        ret = 1;
    }
    return ret;
}

int aud_mput(unsigned int *buf, int bufsize)
{
    int i;
    for (i = 0; i < bufsize; i++)
        AudioArgBuf[_mbuf_z++] = buf[i];
    mput_flush();
    return bufsize;
}

int aud_mput_cb(unsigned int *buf, int bufsize, struct DcsResp *dcsresp)
{
    int i;
    if (_mbuf_z >= 0x100)
        return 0;
    if (_mresp_z >= 0x20)
        return 0;
    for (i = 0; i < bufsize; i++)
        AudioArgBuf[_mbuf_z++] = buf[i];
    _mresp[_mresp_z++] = dcsresp;
    mput_flush();
    return bufsize;
}

static void aux_update(void);

int aud_stop_all_sounds(void)
{
    memset(AudioArgs, 0, sizeof(AudioArgs));
    aux_update();
    if (disable_iop) {
        memset(AudioRets, 0, sizeof(AudioRets));
        mput_reset();
        return 0;
    }
    mput_flush();
    IOPHandleAudioRequest(0xD, AudioArgs, AudioRets);
    mput_reset();
    return 0;
}

int aud_stream_stop(void)
{
    memset(AudioArgs, 0, sizeof(AudioArgs));
    aux_update();
    if (disable_iop) {
        memset(AudioRets, 0, sizeof(AudioRets));
        return AudioRets[0];
    }
    mput_flush();
    IOPHandleAudioRequest(0xC, AudioArgs, AudioRets);
    return AudioRets[0];
}

int aud_stream_volume(int volume)
{
    AudioArgBuf[_mbuf_z++] = 0x55AB;
    AudioArgBuf[_mbuf_z++] = volume | 0xFFFF0000;
    mput_flush();
    return 0;
}

void set_stream_playing(int yes)
{
    AudioIsStreaming = (yes != 0) | (AudioIsStreaming & 2);
}

void set_stream_looping(int yes)
{
    AudioIsStreaming = (yes ? 2 : 0) | (AudioIsStreaming & 1);
}

int stream_playing(void)
{
    int playing = AudioIsStreaming & 1;
    if (last_00134AC0 && !playing && _resp && _resp->complete) {
        _resp->complete(_resp);
        _resp = 0;
    }
    last_00134AC0 = playing;
    return playing;
}

static void aux_update(void)
{
    int dis = AuxLevels & 0x20;
    if (block_reent_00134ABC)
        return;
    if (dis && !disable_iop) {
        block_reent_00134ABC = 1;
        aud_stream_stop();
        aud_stop_all_sounds();
        block_reent_00134ABC = 0;
    }
    disable_iop = dis;
}

int audIOP(unsigned int dcsCommand, int want_result)
{
    aux_update();
    if (disable_iop) {
        memset(AudioRets, 0, sizeof(AudioRets));
        return 0;
    }
    mput_flush();
    IOPHandleAudioRequest(dcsCommand, AudioArgs, AudioRets);
    return 0;
}

int aud_init(int resetlevel)
{
    struct _DSMIXBINVOLUMEPAIR VolumePairs[2];
    struct _DSMIXBINS MixBins;
    struct _DSBUFFERDESC dsbdesc;
    struct tWAVEFORMATEX Format;
    int i;
    if (DirectSound8 == 0) {
        DirectSoundCreate(0, &DirectSound8, 0);
        IDirectSound_AddRef(DirectSound8);
        for (i = 0; i < 14; i++) {
            memset(&Format, 0, 0x12);
            Format.nChannels = 1;
            Format.wFormatTag = 1;
            Format.nSamplesPerSec = 12000;
            Format.wBitsPerSample = 16;
            Format.nBlockAlign = 2;
            Format.cbSize = 0;
            Format.nAvgBytesPerSec = 24000;
            memset(&dsbdesc, 0, sizeof(dsbdesc));
            dsbdesc.dwSize = sizeof(dsbdesc);
            dsbdesc.dwFlags = 0xA0;
            dsbdesc.dwBufferBytes = 0;
            dsbdesc.lpwfxFormat = &Format;
            dsbdesc.lpMixBins = &MixBins;
            MixBins.dwMixBinCount = 2;
            MixBins.lpMixBinVolumePairs = VolumePairs;
            VolumePairs[0].dwMixBin = 0;
            VolumePairs[1].dwMixBin = 1;
            VolumePairs[1].lVolume = 0;
            VolumePairs[0].lVolume = 0;
            IDirectSound_CreateSoundBuffer(DirectSound8, &dsbdesc, &DirectSoundBuffers[i], 0);
            IDirectSoundBuffer_AddRef(DirectSoundBuffers[i]);
        }
        lbl_000DB548 = 1;
    }
    memset(AudioArgs, 0, sizeof(AudioArgs));
    AudioBankLoad = 0;
    AudioIOBusy = 0;
    AudioArgs[1] = 0x40000;
    AudioArgs[2] = 0x18000;
    AudioArgs[3] = 0x100;
    audIOP(0x13, 0);
    return 0;
}

int aud_set_output_mode(int stereo)
{
    memset(AudioArgs, 0, sizeof(AudioArgs));
    AudioArgs[0] = stereo;
    return audIOP(3, 0);
}

int aud_poll(float dtime)
{
    struct DcsResp *r;
    adsPoll();
    if (AudioBankLoad) {
        r = _dcsresp;
        _dcsresp = 0;
        if (AudioBankLoad < 0) {
            r->status = 2;
            r->response = 0;
        } else {
            r->status = 0;
            r->response = AudioBankLoad;
        }
        AudioBankLoad = 0;
        r->complete(r);
    }
    if (AudioIOBusy > 0) {
        AudioArgBuf[_mbuf_z++] = 0x55AF;
        AudioArgBuf[_mbuf_z++] = PlayerControl[0].levels;
        if (!mput_flush()) {
            memset(AudioArgs, 0, sizeof(AudioArgs));
            audIOP(2, 0);
        }
    }
    return AudioIOBusy;
}

int aud_reset(void)
{
    int ret;
    memset(AudioArgs, 0, sizeof(AudioArgs));
    AudioIOBusy = -2;
    AudioArgs[0] = 1;
    ret = audIOP(1, 0);
    mput_reset();
    return ret;
}

int aud_remove_bank(int bankidx)
{
    memset(AudioArgs, 0, sizeof(AudioArgs));
    AudioArgs[0] = bankidx;
    if (!disable_iop && audIOP(0x18, 1) >= 0)
        return AudioRets[0];
    return 0;
}

int aud_unload_bank(void)
{
    memset(AudioArgs, 0, sizeof(AudioArgs));
    return audIOP(6, 0);
}

int aud_bank_info(int bankidx, unsigned short *first, unsigned short *num)
{
    int ret;
    memset(AudioArgs, 0, sizeof(AudioArgs));
    AudioArgs[0] = bankidx;
    if (!disable_iop && audIOP(7, 1) >= 0) {
        ret = AudioRets[0];
        *first = (unsigned short)AudioRets[1];
        *num = (unsigned short)AudioRets[2];
    } else {
        ret = -1;
        *first = 0;
        *num = 0;
    }
    return ret;
}

int aud_load_bank(char *filename, int offset, int length, struct DcsResp *dcsresp,
                  int play_while_loading)
{
    int ret = -6;
    if (_dcsresp)
        return -1;
    memset(AudioArgs, 0, sizeof(AudioArgs));
    strncpy(rpc_string, filename, 0x3FF);
    AudioArgs[0] = (unsigned int)(uintptr_t)rpc_string; /* the IOP side matches it (dcs.c) */
    AudioArgs[1] = strlen(rpc_string) + 1;
    AudioArgs[2] = offset;
    AudioArgs[3] = length;
    if (audIOP(4, 1) >= 0 && (ret = AudioRets[0]) >= 0) {
        dcsresp->status = AudioRets[1];
        _dcsresp = dcsresp;
    }
    return ret;
}

int aud_stream_set_file(char *filename, int offset, int length)
{
    int ret = -4;
    memset(AudioArgs, 0, sizeof(AudioArgs));
    if (filename == 0) {
        ret = -1;
    } else if (!dbg_disable_streams) {
        strncpy(rpc_string, filename, 0x3FF);
        AudioArgs[0] = (unsigned int)(uintptr_t)rpc_string; /* the IOP side matches it (dcs.c) */
        AudioArgs[1] = strlen(rpc_string) + 1;
        AudioArgs[2] = offset;
        AudioArgs[3] = length;
        if (audIOP(8, 1) >= 0)
            ret = AudioRets[0];
    }
    return ret;
}

int aud_stream_play(int volume, int loop, int stereo, struct DcsResp *streamresp)
{
    int ret = -4;
    memset(AudioArgs, 0, sizeof(AudioArgs));
    if (streamresp == 0) {
        ret = -3;
    } else {
        AudioArgs[0] = volume;
        AudioArgs[1] = loop;
        AudioArgs[2] = stereo;
        if (audIOP(10, 1) >= 0) {
            ret = AudioRets[0];
            _resp = streamresp;
        }
    }
    return ret;
}

int aud_stream_rewind(void)
{
    memset(AudioArgs, 0, sizeof(AudioArgs));
    return audIOP(0xB, 0);
}
