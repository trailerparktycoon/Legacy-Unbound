/* Xbox DirectSound for the port, on the software mixer in
 * src/platform/xdk/audio (docs/audio.md).
 *
 * Clean room: written from the API names and decorated names in
 * docs/platform-api.md, the publicly documented DirectSound and wave
 * format facts, and what the game's own code was observed to pass (noted
 * per item as "observed"; docs/audio.md has the call sites). No XDK header
 * text is used.
 *
 * Every function is a flat stdcall function, as on the Xbox, where the C++
 * methods are inline wrappers over these. The interface types are opaque.
 */
#ifndef GDL_XDK_DSOUND_H
#define GDL_XDK_DSOUND_H

#include "xdk/xdk_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct IDirectSound IDirectSound, *LPDIRECTSOUND, *LPDIRECTSOUND8;
typedef struct IDirectSoundBuffer IDirectSoundBuffer, *LPDIRECTSOUNDBUFFER, *LPDIRECTSOUNDBUFFER8;
typedef struct IDirectSoundStream IDirectSoundStream, *LPDIRECTSOUNDSTREAM;
typedef struct IUnknown IUnknown, *LPUNKNOWN;
typedef LONGLONG REFERENCE_TIME, *LPREFERENCE_TIME;

/* Shared with d3d8.h, which defines it under the same guard. */
#ifndef GDL_D3DVECTOR_DEFINED
#define GDL_D3DVECTOR_DEFINED
typedef struct _D3DVECTOR {
    FLOAT x, y, z;
} D3DVECTOR;
#endif

/* --- Wave formats ---------------------------------------------------- */

/* Byte-packed, as the Win32 wave format structs are: the Xbox ADPCM format
 * the game fills puts its samples-per-block word right after cbSize at
 * offset 18 (observed in the IOP sound driver's adsAssignVoices). */
#pragma pack(push, 1)
typedef struct tWAVEFORMATEX {
    WORD wFormatTag;
    WORD nChannels;
    DWORD nSamplesPerSec;
    DWORD nAvgBytesPerSec;
    WORD nBlockAlign;
    WORD wBitsPerSample;
    WORD cbSize;
} WAVEFORMATEX, *LPWAVEFORMATEX;
typedef const WAVEFORMATEX *LPCWAVEFORMATEX;

/* WAVEFORMATEX plus the samples per block (cbSize 2). */
typedef struct xbox_adpcmwaveformat_tag {
    WAVEFORMATEX wfx;
    WORD wSamplesPerBlock;
} XBOXADPCMWAVEFORMAT;
#pragma pack(pop)

GDL_XDK_SIZE(WAVEFORMATEX, 18);
GDL_XDK_SIZE(XBOXADPCMWAVEFORMAT, 20);

#define WAVE_FORMAT_PCM 0x0001        /* public wave format registry */
#define WAVE_FORMAT_XBOX_ADPCM 0x0069 /* observed: the game's ADPCM voices */

/* Xbox ADPCM: 36 bytes per channel per block, 64 samples (observed on the
 * game's disc, docs/audio.md). */
#define GDL_XBOX_ADPCM_BLOCK 36
#define GDL_XBOX_ADPCM_SAMPLES 64

/* --- Buffers ---------------------------------------------------------- */

typedef struct _DSMIXBINVOLUMEPAIR {
    DWORD dwMixBin;
    LONG lVolume;
} DSMIXBINVOLUMEPAIR, *LPDSMIXBINVOLUMEPAIR;
typedef const DSMIXBINVOLUMEPAIR *LPCDSMIXBINVOLUMEPAIR;

typedef struct _DSMIXBINS {
    DWORD dwMixBinCount;
    LPCDSMIXBINVOLUMEPAIR lpMixBinVolumePairs;
} DSMIXBINS, *LPDSMIXBINS;
typedef const DSMIXBINS *LPCDSMIXBINS;

/* Observed in _aud_init: dwSize 0x18, then flags, bytes, format, mix bins
 * and the input mix bin. */
typedef struct _DSBUFFERDESC {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwBufferBytes;
    LPWAVEFORMATEX lpwfxFormat;
    LPCDSMIXBINS lpMixBins;
    DWORD dwInputMixBin;
} DSBUFFERDESC, *LPDSBUFFERDESC;
typedef const DSBUFFERDESC *LPCDSBUFFERDESC;

GDL_XDK_SIZE(DSMIXBINVOLUMEPAIR, 8);
GDL_XDK_SIZE(DSMIXBINS, 8);
GDL_XDK_SIZE(DSBUFFERDESC, 24);

/* Buffer flags (the public DirectSound values; the game passes 0xA0). */
#define DSBCAPS_CTRL3D 0x00000010
#define DSBCAPS_CTRLFREQUENCY 0x00000020
#define DSBCAPS_CTRLVOLUME 0x00000080
#define DSBCAPS_CTRLPOSITIONNOTIFY 0x00000100
#define DSBCAPS_MIXIN 0x00002000
#define DSBCAPS_FXIN 0x00080000

/* Voice headroom, hundredths of a dB: what the XDK gives a buffer that
 * is neither 3D nor a mix-in or effects-in buffer. */
#define DSBHEADROOM_DEFAULT 600

/* Play flags. Bit 0 loops (public DirectSound value). The game passes 2
 * and 3; the port treats bit 1 as "from the start". */
#define DSBPLAY_LOOPING 0x00000001
#define DSBPLAY_FROMSTART 0x00000002

/* GetStatus (the public DirectSound values). */
#define DSBSTATUS_PLAYING 0x00000001
#define DSBSTATUS_LOOPING 0x00000004

/* Lock flags (the public DirectSound values). */
#define DSBLOCK_FROMWRITECURSOR 0x00000001
#define DSBLOCK_ENTIREBUFFER 0x00000002

/* Volume in hundredths of a decibel. */
#define DSBVOLUME_MIN (-10000)
#define DSBVOLUME_MAX 0
#define DSBFREQUENCY_ORIGINAL 0
#define DSBFREQUENCY_MIN 188
#define DSBFREQUENCY_MAX 191983
/* Pitch is 4096ths of an octave from 48 kHz: observed in
 * XAudioCalculatePitch, which returns round(4096 * log2(freq / 48000)). */
#define DSBPITCH_MIN (-32768)
#define DSBPITCH_MAX 4095

/* Mix bins. Front left 0 and right 1 are observed (_aud_init); the
 * others follow the usual speaker order. The port mixes 0 to the left, 1
 * to the right and 2 (centre) to both. */
#define DSMIXBIN_FRONT_LEFT 0
#define DSMIXBIN_FRONT_RIGHT 1
#define DSMIXBIN_FRONT_CENTER 2
#define DSMIXBIN_LOW_FREQUENCY 3
#define DSMIXBIN_BACK_LEFT 4
#define DSMIXBIN_BACK_RIGHT 5

/* --- Device ----------------------------------------------------------- */

/* Not called by the game; four counters. */
typedef struct _DSCAPS {
    DWORD dwFree2DBuffers;
    DWORD dwFree3DBuffers;
    DWORD dwFreeBufferSGEs;
    DWORD dwMemoryAllocated;
} DSCAPS, *LPDSCAPS;
GDL_XDK_SIZE(DSCAPS, 16);

/* Not checked against the game (it sets no 3D parameters); the public
 * DirectSound layouts. Accepted and ignored. */
typedef struct _DS3DBUFFER {
    DWORD dwSize;
    D3DVECTOR vPosition;
    D3DVECTOR vVelocity;
    DWORD dwInsideConeAngle;
    DWORD dwOutsideConeAngle;
    D3DVECTOR vConeOrientation;
    LONG lConeOutsideVolume;
    FLOAT flMinDistance;
    FLOAT flMaxDistance;
    DWORD dwMode;
} DS3DBUFFER, *LPDS3DBUFFER;
typedef const DS3DBUFFER *LPCDS3DBUFFER;

typedef struct _DS3DLISTENER {
    DWORD dwSize;
    D3DVECTOR vPosition;
    D3DVECTOR vVelocity;
    D3DVECTOR vOrientFront;
    D3DVECTOR vOrientTop;
    FLOAT flDistanceFactor;
    FLOAT flRolloffFactor;
    FLOAT flDopplerFactor;
} DS3DLISTENER, *LPDS3DLISTENER;
typedef const DS3DLISTENER *LPCDS3DLISTENER;

GDL_XDK_SIZE(DS3DBUFFER, 64);
GDL_XDK_SIZE(DS3DLISTENER, 64);

#define DS3D_IMMEDIATE 0x00000000
#define DS3D_DEFERRED 0x00000001

/* Not called by the game; the port reports stereo. */
#define DSSPEAKER_STEREO 0x00000002

/* --- Functions (all stdcall, decorated _Name@N on 32-bit) -------------- */

HRESULT WINAPI DirectSoundCreate(LPVOID pguid, LPDIRECTSOUND *ppDirectSound, LPUNKNOWN pUnkOuter);
HRESULT WINAPI DirectSoundCreateBuffer(LPCDSBUFFERDESC pdsbd, LPDIRECTSOUNDBUFFER *ppBuffer);
VOID WINAPI DirectSoundDoWork(void);

ULONG WINAPI IDirectSound_AddRef(LPDIRECTSOUND pDirectSound);
ULONG WINAPI IDirectSound_Release(LPDIRECTSOUND pDirectSound);
HRESULT WINAPI IDirectSound_GetCaps(LPDIRECTSOUND pDirectSound, LPDSCAPS pdsc);
HRESULT WINAPI IDirectSound_GetSpeakerConfig(LPDIRECTSOUND pDirectSound, LPDWORD pdwSpeakerConfig);
HRESULT WINAPI IDirectSound_GetTime(LPDIRECTSOUND pDirectSound, REFERENCE_TIME *prtCurrent);
HRESULT WINAPI IDirectSound_CreateSoundBuffer(LPDIRECTSOUND pDirectSound, LPCDSBUFFERDESC pdsbd,
                                              LPDIRECTSOUNDBUFFER *ppBuffer, LPUNKNOWN pUnkOuter);
HRESULT WINAPI IDirectSound_SetAllParameters(LPDIRECTSOUND pDirectSound, LPCDS3DLISTENER pds3dl,
                                             DWORD dwApply);

ULONG WINAPI IDirectSoundBuffer_AddRef(LPDIRECTSOUNDBUFFER pBuffer);
ULONG WINAPI IDirectSoundBuffer_Release(LPDIRECTSOUNDBUFFER pBuffer);
HRESULT WINAPI IDirectSoundBuffer_GetStatus(LPDIRECTSOUNDBUFFER pBuffer, LPDWORD pdwStatus);
HRESULT WINAPI IDirectSoundBuffer_GetCurrentPosition(LPDIRECTSOUNDBUFFER pBuffer, LPDWORD pdwPlayCursor,
                                                     LPDWORD pdwWriteCursor);
HRESULT WINAPI IDirectSoundBuffer_Play(LPDIRECTSOUNDBUFFER pBuffer, DWORD dwReserved1, DWORD dwReserved2,
                                       DWORD dwFlags);
HRESULT WINAPI IDirectSoundBuffer_Stop(LPDIRECTSOUNDBUFFER pBuffer);
HRESULT WINAPI IDirectSoundBuffer_Lock(LPDIRECTSOUNDBUFFER pBuffer, DWORD dwOffset, DWORD dwBytes,
                                       LPVOID *ppvAudioPtr1, LPDWORD pdwAudioBytes1, LPVOID *ppvAudioPtr2,
                                       LPDWORD pdwAudioBytes2, DWORD dwFlags);
HRESULT WINAPI IDirectSoundBuffer_Unlock(LPDIRECTSOUNDBUFFER pBuffer, LPVOID pvAudioPtr1, DWORD dwAudioBytes1,
                                         LPVOID pvAudioPtr2, DWORD dwAudioBytes2);
HRESULT WINAPI IDirectSoundBuffer_SetBufferData(LPDIRECTSOUNDBUFFER pBuffer, LPVOID pvBufferData,
                                                DWORD dwBufferBytes);
HRESULT WINAPI IDirectSoundBuffer_SetFormat(LPDIRECTSOUNDBUFFER pBuffer, LPCWAVEFORMATEX pwfxFormat);
HRESULT WINAPI IDirectSoundBuffer_SetCurrentPosition(LPDIRECTSOUNDBUFFER pBuffer, DWORD dwPlayCursor);
HRESULT WINAPI IDirectSoundBuffer_SetLoopRegion(LPDIRECTSOUNDBUFFER pBuffer, DWORD dwLoopStart,
                                                DWORD dwLoopLength);
HRESULT WINAPI IDirectSoundBuffer_SetVolume(LPDIRECTSOUNDBUFFER pBuffer, LONG lVolume);
HRESULT WINAPI IDirectSoundBuffer_SetFrequency(LPDIRECTSOUNDBUFFER pBuffer, DWORD dwFrequency);
HRESULT WINAPI IDirectSoundBuffer_SetPitch(LPDIRECTSOUNDBUFFER pBuffer, LONG lPitch);
HRESULT WINAPI IDirectSoundBuffer_SetHeadroom(LPDIRECTSOUNDBUFFER pBuffer, DWORD dwHeadroom);
HRESULT WINAPI IDirectSoundBuffer_SetMixBins(LPDIRECTSOUNDBUFFER pBuffer, LPCDSMIXBINS pMixBins);
HRESULT WINAPI IDirectSoundBuffer_SetMixBinVolumes(LPDIRECTSOUNDBUFFER pBuffer, LPCDSMIXBINS pMixBins);
HRESULT WINAPI IDirectSoundBuffer_SetPosition(LPDIRECTSOUNDBUFFER pBuffer, FLOAT x, FLOAT y, FLOAT z,
                                              DWORD dwApply);
HRESULT WINAPI IDirectSoundBuffer_SetVelocity(LPDIRECTSOUNDBUFFER pBuffer, FLOAT x, FLOAT y, FLOAT z,
                                              DWORD dwApply);
HRESULT WINAPI IDirectSoundBuffer_SetAllParameters(LPDIRECTSOUNDBUFFER pBuffer, LPCDS3DBUFFER pds3db,
                                                   DWORD dwApply);

/* The WMV player pauses its stream; streams are not mixed yet. */
HRESULT WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM pStream, DWORD dwPause);

/* Port helpers: Xbox ADPCM decode of one block per channel (out gets
 * 64 * channels interleaved samples), and the decibel conversion the mixer
 * uses (hundredths of a dB to a Q16 gain). */
void gdl_xbox_adpcm_decode(const uint8_t *block, int channels, int16_t *out);
int32_t gdl_ds_gain_q16(LONG hundredths_db);

#ifdef __cplusplus
}
#endif

#endif /* GDL_XDK_DSOUND_H */
