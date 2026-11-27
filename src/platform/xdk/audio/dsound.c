/* DirectSound objects: the device, buffers and their controls, over the
 * mixer in mix.c (docs/audio.md). Every call that touches what the mixer
 * reads takes the mixer lock. */
#include "audio_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The Xbox has one DirectSound object; every create returns it. */
struct IDirectSound {
    LONG refs;
};
static IDirectSound device;

/* --- Device ----------------------------------------------------------- */

HRESULT WINAPI DirectSoundCreate(LPVOID pguid, LPDIRECTSOUND *ppDirectSound, LPUNKNOWN pUnkOuter)
{
    (void)pguid;
    (void)pUnkOuter;
    if (!ppDirectSound)
        return E_INVALIDARG;
    device.refs++;
    *ppDirectSound = &device;
    return S_OK;
}

VOID WINAPI DirectSoundDoWork(void)
{
    /* The mixer runs from gdl_audio_frame or the SDL callback. */
}

ULONG WINAPI IDirectSound_AddRef(LPDIRECTSOUND pDirectSound)
{
    return pDirectSound ? (ULONG)++pDirectSound->refs : 0;
}

ULONG WINAPI IDirectSound_Release(LPDIRECTSOUND pDirectSound)
{
    if (!pDirectSound || pDirectSound->refs <= 0)
        return 0;
    return (ULONG)--pDirectSound->refs;
}

HRESULT WINAPI IDirectSound_GetCaps(LPDIRECTSOUND pDirectSound, LPDSCAPS pdsc)
{
    (void)pDirectSound;
    if (!pdsc)
        return E_INVALIDARG;
    pdsc->dwFree2DBuffers = 256;
    pdsc->dwFree3DBuffers = 64;
    pdsc->dwFreeBufferSGEs = 2047;
    pdsc->dwMemoryAllocated = 0;
    return S_OK;
}

HRESULT WINAPI IDirectSound_GetSpeakerConfig(LPDIRECTSOUND pDirectSound, LPDWORD pdwSpeakerConfig)
{
    (void)pDirectSound;
    if (!pdwSpeakerConfig)
        return E_INVALIDARG;
    *pdwSpeakerConfig = DSSPEAKER_STEREO;
    return S_OK;
}

HRESULT WINAPI IDirectSound_GetTime(LPDIRECTSOUND pDirectSound, REFERENCE_TIME *prtCurrent)
{
    (void)pDirectSound;
    if (!prtCurrent)
        return E_INVALIDARG;
    /* 100 ns units of mixed audio, so it follows the fixed clock too. */
    *prtCurrent = (REFERENCE_TIME)(gdl_ds_mixed_frames() * 10000000u / GDL_MIX_RATE);
    return S_OK;
}

HRESULT WINAPI IDirectSound_SetAllParameters(LPDIRECTSOUND pDirectSound, LPCDS3DLISTENER pds3dl, DWORD dwApply)
{
    (void)pDirectSound;
    (void)pds3dl;
    (void)dwApply;
    return S_OK;
}

/* --- Buffers ---------------------------------------------------------- */

/* Takes a format; returns 0 if the mixer cannot play it. */
static int set_format(IDirectSoundBuffer *b, LPCWAVEFORMATEX f)
{
    if (!f || f->nChannels < 1 || f->nChannels > 2 || f->nSamplesPerSec == 0)
        return 0;
    if (f->wFormatTag == WAVE_FORMAT_PCM) {
        if (f->wBitsPerSample != 8 && f->wBitsPerSample != 16)
            return 0;
        b->block = (DWORD)f->nChannels * f->wBitsPerSample / 8;
    } else if (f->wFormatTag == WAVE_FORMAT_XBOX_ADPCM) {
        b->block = (DWORD)GDL_XBOX_ADPCM_BLOCK * f->nChannels;
    } else {
        return 0;
    }
    b->tag = f->wFormatTag;
    b->channels = f->nChannels;
    b->bits = f->wBitsPerSample;
    b->format_rate = f->nSamplesPerSec;
    return 1;
}

static void set_mix_bins(IDirectSoundBuffer *b, LPCDSMIXBINS bins, int volumes_only)
{
    DWORD i;
    int k;

    if (!volumes_only)
        for (k = 0; k < 3; k++)
            b->bin_volume[k] = DSBVOLUME_MIN;
    if (!bins || !bins->lpMixBinVolumePairs) {
        /* No mix bins: front left and right at full volume. */
        if (!volumes_only)
            b->bin_volume[0] = b->bin_volume[1] = 0;
        return;
    }
    for (i = 0; i < bins->dwMixBinCount; i++) {
        DWORD bin = bins->lpMixBinVolumePairs[i].dwMixBin;
        if (bin <= DSMIXBIN_FRONT_CENTER)
            b->bin_volume[bin] = bins->lpMixBinVolumePairs[i].lVolume;
    }
}

HRESULT WINAPI DirectSoundCreateBuffer(LPCDSBUFFERDESC pdsbd, LPDIRECTSOUNDBUFFER *ppBuffer)
{
    IDirectSoundBuffer *b;

    if (!pdsbd || !ppBuffer)
        return E_INVALIDARG;
    *ppBuffer = NULL;
    b = (IDirectSoundBuffer *)gdl_xdk_calloc(1, sizeof(*b));
    if (!b)
        return E_OUTOFMEMORY;
    b->refs = 1;
    if (pdsbd->lpwfxFormat && !set_format(b, pdsbd->lpwfxFormat)) {
        gdl_xdk_free(b);
        return E_INVALIDARG;
    }
    if (pdsbd->dwBufferBytes) {
        b->owned = (uint8_t *)gdl_xdk_calloc(1, pdsbd->dwBufferBytes);
        if (!b->owned) {
            gdl_xdk_free(b);
            return E_OUTOFMEMORY;
        }
        /* Silence for 8-bit PCM is 0x80. */
        if (b->tag == WAVE_FORMAT_PCM && b->bits == 8)
            memset(b->owned, 0x80, pdsbd->dwBufferBytes);
        b->data = b->owned;
        b->bytes = pdsbd->dwBufferBytes;
    }
    set_mix_bins(b, pdsbd->lpMixBins, 0);
    /* As CDirectSoundVoiceSettings::Initialize does (0xD5F99 in the
     * retail XBE): 6 dB for a plain buffer, none for 3D, mix-in or
     * effects-in ones. */
    b->headroom = pdsbd->dwFlags & (DSBCAPS_CTRL3D | DSBCAPS_MIXIN | DSBCAPS_FXIN) ? 0 : DSBHEADROOM_DEFAULT;
    gdl_ds_lock();
    gdl_ds_update(b);
    gdl_ds_link(b);
    gdl_ds_unlock();
    *ppBuffer = b;
    return S_OK;
}

HRESULT WINAPI IDirectSound_CreateSoundBuffer(LPDIRECTSOUND pDirectSound, LPCDSBUFFERDESC pdsbd,
                                              LPDIRECTSOUNDBUFFER *ppBuffer, LPUNKNOWN pUnkOuter)
{
    (void)pDirectSound;
    (void)pUnkOuter;
    return DirectSoundCreateBuffer(pdsbd, ppBuffer);
}

ULONG WINAPI IDirectSoundBuffer_AddRef(LPDIRECTSOUNDBUFFER b)
{
    return b ? (ULONG)++b->refs : 0;
}

ULONG WINAPI IDirectSoundBuffer_Release(LPDIRECTSOUNDBUFFER b)
{
    LONG left;

    if (!b || b->refs <= 0)
        return 0;
    left = --b->refs;
    if (left == 0) {
        gdl_ds_lock();
        gdl_ds_unlink(b);
        gdl_ds_unlock();
        gdl_xdk_free(b->owned);
        gdl_xdk_free(b);
    }
    return (ULONG)left;
}

/* Byte offset of a source frame, at the start of its ADPCM block. */
static DWORD frame_to_bytes(const IDirectSoundBuffer *b, uint32_t frame)
{
    if (b->tag == WAVE_FORMAT_XBOX_ADPCM)
        return (DWORD)(frame / GDL_XBOX_ADPCM_SAMPLES) * b->block;
    return (DWORD)frame * b->block;
}

static uint32_t bytes_to_frame(const IDirectSoundBuffer *b, DWORD bytes)
{
    if (!b->block)
        return 0;
    if (b->tag == WAVE_FORMAT_XBOX_ADPCM)
        return (uint32_t)(bytes / b->block) * GDL_XBOX_ADPCM_SAMPLES;
    return (uint32_t)(bytes / b->block);
}

HRESULT WINAPI IDirectSoundBuffer_GetStatus(LPDIRECTSOUNDBUFFER b, LPDWORD pdwStatus)
{
    DWORD s = 0;

    if (!b || !pdwStatus)
        return E_INVALIDARG;
    gdl_ds_lock();
    if (b->playing)
        s = DSBSTATUS_PLAYING | (b->looping ? DSBSTATUS_LOOPING : 0);
    gdl_ds_unlock();
    *pdwStatus = s;
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_GetCurrentPosition(LPDIRECTSOUNDBUFFER b, LPDWORD pdwPlayCursor,
                                                     LPDWORD pdwWriteCursor)
{
    DWORD play, write;

    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    /* The play cursor is the next byte the mixer reads; the write cursor
     * is one block (one PCM frame or one ADPCM block) past it. */
    play = frame_to_bytes(b, b->pos);
    write = play;
    if (b->bytes) {
        write = play + b->block;
        if (write >= b->bytes)
            write -= b->bytes;
    }
    gdl_ds_unlock();
    if (pdwPlayCursor)
        *pdwPlayCursor = play;
    if (pdwWriteCursor)
        *pdwWriteCursor = write;
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_Play(LPDIRECTSOUNDBUFFER b, DWORD dwReserved1, DWORD dwReserved2,
                                       DWORD dwFlags)
{
    (void)dwReserved1;
    (void)dwReserved2;
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    if (dwFlags & DSBPLAY_FROMSTART) {
        b->pos = b->frac = 0;
        b->cache_block[0] = b->cache_block[1] = -1;
    }
    b->looping = (dwFlags & DSBPLAY_LOOPING) != 0;
    b->playing = 1;
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_Stop(LPDIRECTSOUNDBUFFER b)
{
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    b->playing = b->looping = 0;
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_Lock(LPDIRECTSOUNDBUFFER b, DWORD dwOffset, DWORD dwBytes,
                                       LPVOID *ppvAudioPtr1, LPDWORD pdwAudioBytes1, LPVOID *ppvAudioPtr2,
                                       LPDWORD pdwAudioBytes2, DWORD dwFlags)
{
    DWORD first;

    if (!b || !ppvAudioPtr1 || !pdwAudioBytes1 || !b->data || !b->bytes)
        return E_INVALIDARG;
    if (dwFlags & DSBLOCK_FROMWRITECURSOR)
        IDirectSoundBuffer_GetCurrentPosition(b, NULL, &dwOffset);
    if (dwFlags & DSBLOCK_ENTIREBUFFER)
        dwBytes = b->bytes;
    if (dwOffset >= b->bytes || dwBytes > b->bytes)
        return E_INVALIDARG;
    first = b->bytes - dwOffset;
    if (first > dwBytes)
        first = dwBytes;
    *ppvAudioPtr1 = b->data + dwOffset;
    *pdwAudioBytes1 = first;
    if (ppvAudioPtr2)
        *ppvAudioPtr2 = dwBytes > first ? b->data : NULL;
    if (pdwAudioBytes2)
        *pdwAudioBytes2 = dwBytes - first;
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_Unlock(LPDIRECTSOUNDBUFFER b, LPVOID pvAudioPtr1, DWORD dwAudioBytes1,
                                         LPVOID pvAudioPtr2, DWORD dwAudioBytes2)
{
    (void)pvAudioPtr1;
    (void)dwAudioBytes1;
    (void)pvAudioPtr2;
    (void)dwAudioBytes2;
    return b ? S_OK : E_INVALIDARG;
}

HRESULT WINAPI IDirectSoundBuffer_SetBufferData(LPDIRECTSOUNDBUFFER b, LPVOID pvBufferData, DWORD dwBufferBytes)
{
    if (!b || (!pvBufferData && dwBufferBytes))
        return E_INVALIDARG;
    gdl_ds_lock();
    /* The mixer reads the caller's memory in place, as the Xbox does. */
    b->data = (uint8_t *)pvBufferData;
    b->bytes = pvBufferData ? dwBufferBytes : 0;
    if (!b->data)
        b->playing = b->looping = 0;
    gdl_ds_update(b);
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetFormat(LPDIRECTSOUNDBUFFER b, LPCWAVEFORMATEX pwfxFormat)
{
    HRESULT hr = S_OK;

    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    if (set_format(b, pwfxFormat))
        gdl_ds_update(b);
    else
        hr = E_INVALIDARG;
    gdl_ds_unlock();
    return hr;
}

HRESULT WINAPI IDirectSoundBuffer_SetCurrentPosition(LPDIRECTSOUNDBUFFER b, DWORD dwPlayCursor)
{
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    b->pos = bytes_to_frame(b, dwPlayCursor);
    b->frac = 0;
    if (b->pos >= b->frames)
        b->pos = 0;
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetLoopRegion(LPDIRECTSOUNDBUFFER b, DWORD dwLoopStart, DWORD dwLoopLength)
{
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    b->loop_start = dwLoopStart;
    b->loop_length = dwLoopLength;
    gdl_ds_update(b);
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetVolume(LPDIRECTSOUNDBUFFER b, LONG lVolume)
{
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    b->volume = lVolume < DSBVOLUME_MIN ? DSBVOLUME_MIN : lVolume > 0 ? 0 : lVolume;
    gdl_ds_update(b);
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetFrequency(LPDIRECTSOUNDBUFFER b, DWORD dwFrequency)
{
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    b->frequency = dwFrequency;
    gdl_ds_update(b);
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetPitch(LPDIRECTSOUNDBUFFER b, LONG lPitch)
{
    double f;

    if (!b)
        return E_INVALIDARG;
    /* 4096ths of an octave from 48 kHz (docs/audio.md). */
    f = 48000.0 * pow(2.0, (double)lPitch / 4096.0);
    gdl_ds_lock();
    b->frequency = (DWORD)(f + 0.5);
    if (b->frequency == 0)
        b->frequency = 1;
    gdl_ds_update(b);
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetHeadroom(LPDIRECTSOUNDBUFFER b, DWORD dwHeadroom)
{
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    b->headroom = dwHeadroom > 10000 ? 10000 : (LONG)dwHeadroom;
    gdl_ds_update(b);
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetMixBins(LPDIRECTSOUNDBUFFER b, LPCDSMIXBINS pMixBins)
{
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    set_mix_bins(b, pMixBins, 0);
    gdl_ds_update(b);
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetMixBinVolumes(LPDIRECTSOUNDBUFFER b, LPCDSMIXBINS pMixBins)
{
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    set_mix_bins(b, pMixBins, 1);
    gdl_ds_update(b);
    gdl_ds_unlock();
    return S_OK;
}

/* 3D: accepted and ignored until something needs it. */
HRESULT WINAPI IDirectSoundBuffer_SetPosition(LPDIRECTSOUNDBUFFER b, FLOAT x, FLOAT y, FLOAT z, DWORD dwApply)
{
    (void)x;
    (void)y;
    (void)z;
    (void)dwApply;
    return b ? S_OK : E_INVALIDARG;
}

HRESULT WINAPI IDirectSoundBuffer_SetVelocity(LPDIRECTSOUNDBUFFER b, FLOAT x, FLOAT y, FLOAT z, DWORD dwApply)
{
    (void)x;
    (void)y;
    (void)z;
    (void)dwApply;
    return b ? S_OK : E_INVALIDARG;
}

HRESULT WINAPI IDirectSoundBuffer_SetAllParameters(LPDIRECTSOUNDBUFFER b, LPCDS3DBUFFER pds3db, DWORD dwApply)
{
    (void)pds3db;
    (void)dwApply;
    return b ? S_OK : E_INVALIDARG;
}

HRESULT WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM pStream, DWORD dwPause)
{
    (void)pStream;
    (void)dwPause;
    return S_OK;
}
