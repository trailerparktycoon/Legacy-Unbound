// The XDK types and entry points xboxwmvplayer\wmvplayer.cpp uses, with
// the layouts the PDB records (t.txt) and the names the XBE's libraries
// export. Only what the player calls is declared.
#ifndef XDK_XDK_H
#define XDK_XDK_H

#include "shared/gdl_int.h"

// The XDK's LONG and DWORD are 4 bytes: long on the Xbox, int32 on LP64
// hosts (shared/gdl_int.h).
typedef gdl_long32 HRESULT;
typedef gdl_ulong32 DWORD;
typedef unsigned char BYTE;
typedef int BOOL;
typedef __int64 REFERENCE_TIME;

#define S_OK 0
#define S_FALSE 1
#define XMEDIAPACKET_STATUS_PENDING ((HRESULT)0x8000000AL) // E_PENDING

struct D3DDevice;
struct D3DSurface;
struct D3DTexture;
struct IDirectSound;

struct D3DLOCKED_RECT {
    int Pitch;
    void *pBits;
};

struct D3DRECT_ { gdl_long32 left, top, right, bottom; }; // RECT

#define D3DFMT_YUY2 0x24

struct WAVEFORMATEX { // tWAVEFORMATEX
    unsigned short wFormatTag;
    unsigned short nChannels;
    DWORD nSamplesPerSec;
    DWORD nAvgBytesPerSec;
    unsigned short nBlockAlign;
    unsigned short wBitsPerSample;
    unsigned short cbSize;
};

struct XMEDIAPACKET { // _XMEDIAPACKET
    void *pvBuffer;
    DWORD dwMaxSize;
    DWORD *pdwCompletedSize;
    DWORD *pdwStatus;
    void *hCompletionEvent; // union with pContext
    REFERENCE_TIME *prtTimestamp;
};

struct XMEDIAINFO;

struct WMVVIDEOINFO { // _WMVVIDEOINFO
    DWORD dwWidth;
    DWORD dwHeight;
    DWORD dwOutputBitsPerPixel;
    float fFramesPerSecond;
    DWORD dwBitsPerSecond;
};

struct DSSTREAMDESC { // _DSSTREAMDESC
    DWORD dwFlags;
    DWORD dwMaxAttachedPackets;
    WAVEFORMATEX *lpwfxFormat;
    void *lpfnCallback;
    void *lpvContext;
    const void *lpMixBins;
};

// The fixed-size layouts above, on every build (DWORD and LONG 4 bytes).
typedef char D3DRECT__size_check[sizeof(D3DRECT_) == 0x10 ? 1 : -1];
typedef char WAVEFORMATEX_size_check[sizeof(WAVEFORMATEX) == 0x14 ? 1 : -1];
typedef char WMVVIDEOINFO_size_check[sizeof(WMVVIDEOINFO) == 0x14 ? 1 : -1];

#define DSSTREAMPAUSE_RESUME 0
#define DSSTREAMPAUSE_PAUSE 1

// XMediaObject and the WMV decoder: COM-style virtual interfaces.
struct XMediaObject {
    virtual DWORD __stdcall AddRef() = 0;
    virtual DWORD __stdcall Release() = 0;
    virtual HRESULT __stdcall GetInfo(XMEDIAINFO *pInfo) = 0;
    virtual HRESULT __stdcall GetStatus(DWORD *pdwStatus) = 0;
    virtual HRESULT __stdcall Process(const XMEDIAPACKET *pInput, const XMEDIAPACKET *pOutput) = 0;
    virtual HRESULT __stdcall Discontinuity() = 0;
    virtual HRESULT __stdcall Flush() = 0;
};

struct IWMVDecoder : public XMediaObject {
    virtual HRESULT __stdcall GetPlayDuration(REFERENCE_TIME *prtPlayDuration, REFERENCE_TIME *prtPreroll) = 0;
    virtual HRESULT __stdcall GetVideoInfo(WMVVIDEOINFO *pVideoInfo) = 0;
    virtual HRESULT __stdcall GetAudioInfo(WAVEFORMATEX *pAudioInfo) = 0;
    virtual HRESULT __stdcall Seek(REFERENCE_TIME *prtSeekPosition) = 0;
    virtual HRESULT __stdcall ProcessMultiple(const XMEDIAPACKET *pVideoOutput, const XMEDIAPACKET *pAudioOutput) = 0;
};

// IDirectSoundStream: the XMediaObject methods are virtual; the rest are
// inline wrappers around the C entry points, called directly here.
struct IDirectSoundStream : public XMediaObject {
};

extern "C" {
DWORD __stdcall D3DDevice_AddRef(void);
HRESULT __stdcall D3DDevice_CreateTexture(unsigned int Width, unsigned int Height, unsigned int Levels,
                                          DWORD Usage, DWORD Format, DWORD Pool, D3DTexture **ppTexture);
HRESULT __stdcall D3DTexture_LockRect(D3DTexture *pThis, unsigned int Level, D3DLOCKED_RECT *pLockedRect,
                                      const void *pRect, DWORD Flags);
HRESULT __stdcall D3DTexture_GetSurfaceLevel(D3DTexture *pThis, unsigned int Level, D3DSurface **ppSurface);
DWORD __stdcall D3DResource_Release(void *pThis);
void __stdcall D3DDevice_EnableOverlay(BOOL Enable);
void __stdcall D3DDevice_UpdateOverlay(D3DSurface *pSurface, const D3DRECT_ *SrcRect, const D3DRECT_ *DstRect,
                                       BOOL EnableColorKey, DWORD ColorKey);
void __stdcall D3DDevice_BlockUntilVerticalBlank(void);
HRESULT __stdcall D3DDevice_Clear(DWORD Count, const void *pRects, DWORD Flags, DWORD Color, float Z,
                                  DWORD Stencil);
HRESULT __stdcall D3DDevice_Swap(DWORD Flags);

DWORD __stdcall IDirectSound_AddRef(IDirectSound *pThis);
DWORD __stdcall IDirectSound_Release(IDirectSound *pThis);
HRESULT __stdcall IDirectSound_GetTime(IDirectSound *pThis, REFERENCE_TIME *prtCurrent);
HRESULT __stdcall IDirectSoundStream_Pause(IDirectSoundStream *pThis, DWORD dwPause);
void __stdcall DirectSoundDoWork(void);
// The linker folded DirectSoundCreateStream into the identical
// DirectSoundCreateBuffer; the XBE keeps only the latter's address.
HRESULT __stdcall DirectSoundCreateBuffer(const DSSTREAMDESC *pdssd, IDirectSoundStream **ppStream);
#define DirectSoundCreateStream DirectSoundCreateBuffer

HRESULT __stdcall WmvCreateDecoder(const char *pszFileName, void *pCallback, DWORD dwVideoOutputFormat,
                                   void *pvContext, IWMVDecoder **ppWMVDecoder);
}

#endif
