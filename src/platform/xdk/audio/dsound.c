/* DirectSound objects: the device, buffers and their controls, over the
 * mixer in mix.c (docs/audio.md). Every call that touches what the mixer
 * reads takes the mixer lock. */
#include "audio_internal.h"

void gdl_watch_check(const char *where); /* xapi/file.c, GDL_READ_WATCH */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- Rollback (src/game/rollback.c, docs/rollback.md) ------------------ *
 *
 * A go-back puts the game's state back and runs the frames since again;
 * the buffers are the platform's and stay as they are. Without this, each
 * sound a replayed frame starts would start again: a hit heard twice. So
 * each start and stop is kept with the frame it happened in. A replayed
 * frame that starts or stops a buffer as the first run of that frame did
 * leaves it as it is (it is playing, or stopped, already); one that does
 * something new does it, a start skipped on by the frames since; and once
 * the replays end, a sound the first run started that the replays didn't
 * is stopped. Position and data changes in a replayed frame wait for that
 * frame's Play (dropped if it is skipped) or its end.
 *
 * The game picks a free voice by asking each buffer whether it plays, so a
 * replayed frame must see the buffers as they were then, not with the
 * first run's later sounds still going: GetStatus answers from the
 * journal while replaying (playing as before the first run's earliest
 * start, stop or running out since; then as the replays start and stop
 * it, and run out where the first run's sound did). */
uint64_t gdl_ds_frame; /* rollback.c: the frame running now */

#define DSJ_N 2048
enum { DSJ_LIVE, DSJ_PENDING };
static struct {
    IDirectSoundBuffer *b;
    uint64_t frame;
    const uint8_t *data;
    unsigned char stop, state, was; /* was: it played just before */
} dsj[DSJ_N];
static unsigned dsj_head;
static int dsj_replaying;
static unsigned long long dsj_kept, dsj_new, dsj_cut, dsj_moved, dsj_first; /* gdl_ds_replay_stats */
static uint64_t dsj_live; /* the frame the replays catch up to */

/* A replayed frame's position or data change, held for its Play. */
static struct {
    IDirectSoundBuffer *b;
    uint64_t frame;
    int has_pos, has_data;
    DWORD pos;
    uint8_t *data;
    DWORD bytes;
} dsh[64];
static int dsh_n;

static void dsj_add(IDirectSoundBuffer *b, int stop)
{
    {
        static int n;
        if (getenv("GDL_DS_LOG") && (n++ < 400 || getenv("GDL_DS_LOG")[0] == '2'))
            printf("ds: %s %p frame %llu data %p %s playing %d\n", stop ? "stop" : "start", (void *)b,
                   (unsigned long long)gdl_ds_frame, (void *)b->data, dsj_replaying ? "replay" : "live", b->playing);
    }
    unsigned k = dsj_head++ % DSJ_N;
    dsj[k].b = b;
    dsj[k].frame = gdl_ds_frame;
    dsj[k].data = b->data;
    dsj[k].stop = (unsigned char)stop;
    dsj[k].state = DSJ_LIVE;
    dsj[k].was = (unsigned char)(stop == 2 ? 1 : dsj_replaying && b->rp_valid ? b->rp_playing : b->playing);
}

/* In a replay: the first run's matching event of this frame, taken (1), or
 * none (0). */
static int dsj_take(IDirectSoundBuffer *b, int stop)
{
    for (unsigned i = 0; i < DSJ_N; i++)
        if (dsj[i].b == b && dsj[i].state == DSJ_PENDING && dsj[i].frame == gdl_ds_frame && dsj[i].stop == stop &&
            (stop || dsj[i].data == b->data)) {
            dsj[i].state = DSJ_LIVE;
            dsj_kept++;
            return 1;
        }
    return 0;
}

/* mix.c: a one-shot ran out, in this frame (as near as the mixer knows). */
void gdl_ds_note_end(IDirectSoundBuffer *b)
{
    uint64_t f = gdl_ds_frame;
    if (dsj_replaying)
        gdl_ds_frame = dsj_live; /* it ran out now, in the live frame */
    dsj_add(b, 2);
    gdl_ds_frame = f;
}

/* In a replay, buffer b starts what the first run started in this frame on
 * another buffer (the game picked another free voice): that sound moves to
 * b where it is, so it goes on without a break and the game's voice is the
 * one playing it; one that has run out already isn't played again. 1 when
 * taken. */
static int dsj_move(IDirectSoundBuffer *b)
{
    for (unsigned i = 0; i < DSJ_N; i++) {
        IDirectSoundBuffer *o = dsj[i].b;
        if (!o || o == b || dsj[i].state != DSJ_PENDING || dsj[i].stop || dsj[i].frame != gdl_ds_frame ||
            dsj[i].data != b->data)
            continue;
        if (!o->playing || o->data != b->data || o->frames != b->frames) {
            /* Heard to its end already (or the voice has other sound now):
             * not again. */
            dsj[i].b = b;
            dsj[i].state = DSJ_LIVE;
            dsj_moved++;
            return 1;
        }
        b->pos = o->pos;
        b->frac = o->frac;
        b->la = o->la;
        memcpy(b->cache_block, o->cache_block, sizeof(b->cache_block));
        memcpy(b->cache, o->cache, sizeof(b->cache));
        b->cache_next = o->cache_next;
        memcpy(b->hist, o->hist, sizeof(b->hist));
        b->hist_w = o->hist_w;
        b->hist_ok = o->hist_ok;
        b->cur_l = o->cur_l;
        b->cur_r = o->cur_r;
        b->last_l = o->last_l;
        b->last_r = o->last_r;
        b->tail_l = o->tail_l;
        b->tail_r = o->tail_r;
        b->fade = o->fade;
        b->ramp_snap = 0;
        b->playing = 1;
        /* The old voice falls silent where the new one takes over: no tail. */
        o->playing = o->looping = 0;
        o->tail_l = o->tail_r = 0;
        o->last_l = o->last_r = 0;
        dsj[i].b = b;
        dsj[i].state = DSJ_LIVE;
        dsj_moved++;
        return 1;
    }
    return 0;
}

static void apply_pos(IDirectSoundBuffer *b, DWORD bytes_pos);
static void apply_data(IDirectSoundBuffer *b, uint8_t *data, DWORD bytes);

static int dsh_find(IDirectSoundBuffer *b)
{
    for (int i = 0; i < dsh_n; i++)
        if (dsh[i].b == b)
            return i;
    return -1;
}

/* The held changes of buffer b (all of them with b NULL) applied, or (keep
 * 0) dropped. */
static void dsh_flush(IDirectSoundBuffer *b, int keep)
{
    for (int i = 0; i < dsh_n;) {
        if (b && dsh[i].b != b) {
            i++;
            continue;
        }
        if (keep && dsh[i].has_data)
            apply_data(dsh[i].b, dsh[i].data, dsh[i].bytes);
        if (keep && dsh[i].has_pos)
            apply_pos(dsh[i].b, dsh[i].pos);
        dsh[i] = dsh[--dsh_n];
    }
}

/* rollback.c: frames from `from` on are replayed, up to `live`. */
void gdl_ds_replay_begin(uint64_t from, uint64_t live)
{
    gdl_ds_lock();
    for (unsigned i = 0; i < DSJ_N; i++)
        if (dsj[i].b && dsj[i].frame >= from)
            dsj[i].state = DSJ_PENDING;
    /* Each buffer as the first replayed frame sees it: as before the
     * earliest of the first run's events since. */
    for (unsigned i = 0; i < DSJ_N; i++)
        if (dsj[i].b && dsj[i].state == DSJ_PENDING) {
            unsigned first = i;
            for (unsigned k = 0; k < DSJ_N; k++)
                if (dsj[k].b == dsj[i].b && dsj[k].state == DSJ_PENDING &&
                    (dsj[k].frame < dsj[first].frame ||
                     (dsj[k].frame == dsj[first].frame && (k - dsj_head) % DSJ_N < (first - dsj_head) % DSJ_N)))
                    first = k;
            dsj[i].b->rp_valid = 1;
            dsj[i].b->rp_playing = dsj[first].was;
        }
    dsj_replaying = 1;
    dsj_live = live;
    gdl_ds_unlock();
}

/* rollback.c: a frame starts (in a replay or not): held changes of the
 * frame before go in. */
void gdl_ds_frame_begin(uint64_t frame)
{
    gdl_ds_lock();
    if (dsh_n)
        dsh_flush(NULL, 1);
    if (dsj_replaying)
        /* The first run's sounds that ran out before this frame: run out
         * for the replay too, unless it started the buffer again since. */
        for (unsigned i = 0; i < DSJ_N; i++)
            if (dsj[i].b && dsj[i].state == DSJ_PENDING && dsj[i].stop == 2 && dsj[i].frame < frame) {
                int later = 0;
                for (unsigned k = 0; k < DSJ_N; k++)
                    if (dsj[k].b == dsj[i].b && dsj[k].state == DSJ_LIVE && dsj[k].frame >= dsj[i].frame &&
                        dsj[k].stop != 2)
                        later = 1;
                if (!later) {
                    dsj[i].b->rp_valid = 1;
                    dsj[i].b->rp_playing = 0;
                }
            }
    gdl_ds_frame = frame;
    if (getenv("GDL_DS_LOG") && dsj_replaying)
        printf("ds: replay frame %llu\n", (unsigned long long)frame);
    gdl_ds_unlock();
}

/* rollback.c: the replays are over. What the first run started and the
 * replays didn't stops; what it stopped and they didn't stays stopped. */
void gdl_ds_replay_end(void)
{
    gdl_ds_lock();
    if (dsh_n)
        dsh_flush(NULL, 1);
    for (unsigned i = 0; i < DSJ_N; i++)
        if (dsj[i].b && dsj[i].state == DSJ_PENDING) {
            IDirectSoundBuffer *b = dsj[i].b;
            int later = 0;
            for (unsigned k = 0; k < DSJ_N; k++)
                if (k != i && dsj[k].b == b && dsj[k].state == DSJ_LIVE && dsj[k].frame >= dsj[i].frame)
                    later = 1; /* the replays started or stopped it since */
            if (!dsj[i].stop && !later && b->playing) {
                gdl_ds_release(b);
                b->playing = b->looping = 0;
                dsj_cut++;
            }
            dsj[i].b = NULL;
        }
    for (unsigned i = 0; i < DSJ_N; i++)
        if (dsj[i].b)
            dsj[i].b->rp_valid = 0;
    dsj_replaying = 0;
    gdl_ds_unlock();
}

/* rollback.c's summary: a replay's starts and stops that the first run
 * made already (left as they were), new ones, and sounds stopped at the
 * replays' end. */
void gdl_ds_replay_stats(unsigned long long *first, unsigned long long *kept, unsigned long long *added,
                         unsigned long long *cut)
{
    *first = dsj_first;
    *kept = dsj_kept + dsj_moved;
    *added = dsj_new;
    *cut = dsj_cut;
}

static void dsj_forget(IDirectSoundBuffer *b)
{
    for (unsigned i = 0; i < DSJ_N; i++)
        if (dsj[i].b == b)
            dsj[i].b = NULL;
    for (int i = 0; i < dsh_n;)
        if (dsh[i].b == b)
            dsh[i] = dsh[--dsh_n];
        else
            i++;
}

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
    gdl_watch_check("DirectSoundCreateBuffer");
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
        b->owned = (uint8_t *)gdl_xdk_calloc_data(1, pdsbd->dwBufferBytes);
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
    gdl_watch_check("IDirectSoundBuffer_AddRef");
    return b ? (ULONG)++b->refs : 0;
}

ULONG WINAPI IDirectSoundBuffer_Release(LPDIRECTSOUNDBUFFER b)
{
    gdl_watch_check("IDirectSoundBuffer_Release");
    LONG left;

    if (!b || b->refs <= 0)
        return 0;
    left = --b->refs;
    if (left == 0) {
        gdl_ds_lock();
        gdl_ds_unlink(b);
        dsj_forget(b);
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
    gdl_watch_check("IDirectSoundBuffer_GetStatus");
    DWORD s = 0;

    if (!b || !pdwStatus)
        return E_INVALIDARG;
    gdl_ds_lock();
    if (dsj_replaying && b->rp_valid ? b->rp_playing : b->playing)
        s = DSBSTATUS_PLAYING | (b->looping ? DSBSTATUS_LOOPING : 0);
    gdl_ds_unlock();
    *pdwStatus = s;
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_GetCurrentPosition(LPDIRECTSOUNDBUFFER b, LPDWORD pdwPlayCursor,
                                                     LPDWORD pdwWriteCursor)
{
    gdl_watch_check("IDirectSoundBuffer_GetCurrentPosition");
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
    gdl_watch_check("IDirectSoundBuffer_Play");
    (void)dwReserved1;
    (void)dwReserved2;
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    {
        int start = (dwFlags & DSBPLAY_FROMSTART) || !b->playing;
        if (dsj_replaying) {
            /* Rollback (above): the first run played it in this frame too,
             * so it plays already (or has run out): as it is. */
            int h = dsh_find(b);
            uint8_t *was = b->data;
            int same;
            if (h >= 0 && dsh[h].has_data)
                b->data = dsh[h].data; /* matched on the data it would play */
            same = dsj_take(b, 0);
            b->data = was;
            if (same) {
                dsh_flush(b, 0);
                b->rp_valid = b->rp_playing = 1;
                gdl_ds_unlock();
                return S_OK;
            }
            dsh_flush(b, 1);
            start = (dwFlags & DSBPLAY_FROMSTART) || !(b->rp_valid ? b->rp_playing : b->playing);
            b->rp_valid = b->rp_playing = 1;
            if (start && dsj_move(b)) {
                b->looping = (dwFlags & DSBPLAY_LOOPING) != 0;
                gdl_ds_unlock();
                return S_OK;
            }
        }
        if (start) {
            dsj_add(b, 0);
            if (dsj_replaying)
                dsj_new++;
            else
                dsj_first++;
        }
        if (dwFlags & DSBPLAY_FROMSTART) {
            gdl_ds_release(b);
            b->pos = b->frac = 0;
            b->cache_block[0] = b->cache_block[1] = -1;
        }
        if (start && dsj_replaying && b->frames && dsj_live > gdl_ds_frame) {
            /* A start the first run didn't have: on by the frames since, so
             * it sounds where it belongs (34 ms a frame). */
            uint64_t skip = (dsj_live - gdl_ds_frame) * (uint64_t)(b->frequency ? b->frequency : b->format_rate) *
                            34u / 1000u;
            if (b->pos + skip < b->frames)
                b->pos += (uint32_t)skip;
            b->hist_ok = 0;
        }
    }
    b->looping = (dwFlags & DSBPLAY_LOOPING) != 0;
    b->hist_ok = 0;
    if (!b->playing)
        b->ramp_snap = 1;
    b->playing = 1;
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_Stop(LPDIRECTSOUNDBUFFER b)
{
    gdl_watch_check("IDirectSoundBuffer_Stop");
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    if (dsj_replaying) {
        int same = dsj_take(b, 1);
        dsh_flush(b, !same);
        b->rp_valid = 1;
        b->rp_playing = 0;
        if (same) {
            /* Rollback (above): the first run stopped it in this frame too;
             * what it did after that stands. */
            gdl_ds_unlock();
            return S_OK;
        }
    }
    dsj_add(b, 1);
    gdl_ds_release(b);
    b->playing = b->looping = 0;
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_Lock(LPDIRECTSOUNDBUFFER b, DWORD dwOffset, DWORD dwBytes,
                                       LPVOID *ppvAudioPtr1, LPDWORD pdwAudioBytes1, LPVOID *ppvAudioPtr2,
                                       LPDWORD pdwAudioBytes2, DWORD dwFlags)
{
    gdl_watch_check("IDirectSoundBuffer_Lock");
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
    gdl_watch_check("IDirectSoundBuffer_Unlock");
    (void)pvAudioPtr1;
    (void)dwAudioBytes1;
    (void)pvAudioPtr2;
    (void)dwAudioBytes2;
    if (!b)
        return E_INVALIDARG;
    /* New data may lie in the resampler's look-ahead: read it again. */
    gdl_ds_lock();
    b->hist_ok = 0;
    gdl_ds_unlock();
    return S_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetBufferData(LPDIRECTSOUNDBUFFER b, LPVOID pvBufferData, DWORD dwBufferBytes)
{
    gdl_watch_check("IDirectSoundBuffer_SetBufferData");
    if (!b || (!pvBufferData && dwBufferBytes))
        return E_INVALIDARG;
    gdl_ds_lock();
    if (dsj_replaying && b->playing && (uint8_t *)pvBufferData != b->data) {
        /* Held for this frame's Play (rollback, above). */
        int h = dsh_find(b);
        if (h < 0 && dsh_n < (int)(sizeof(dsh) / sizeof(dsh[0]))) {
            h = dsh_n++;
            memset(&dsh[h], 0, sizeof(dsh[h]));
            dsh[h].b = b;
        }
        if (h >= 0) {
            dsh[h].frame = gdl_ds_frame;
            dsh[h].has_data = 1;
            dsh[h].data = (uint8_t *)pvBufferData;
            dsh[h].bytes = dwBufferBytes;
            gdl_ds_unlock();
            return S_OK;
        }
    }
    apply_data(b, (uint8_t *)pvBufferData, dwBufferBytes);
    gdl_ds_unlock();
    return S_OK;
}

static void apply_data(IDirectSoundBuffer *b, uint8_t *data, DWORD bytes)
{
    /* The mixer reads the caller's memory in place, as the Xbox does. */
    if (data != b->data)
        gdl_ds_release(b);
    b->data = data;
    b->bytes = data ? bytes : 0;
    if (!b->data)
        b->playing = b->looping = 0;
    gdl_ds_update(b);
}

HRESULT WINAPI IDirectSoundBuffer_SetFormat(LPDIRECTSOUNDBUFFER b, LPCWAVEFORMATEX pwfxFormat)
{
    gdl_watch_check("IDirectSoundBuffer_SetFormat");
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
    gdl_watch_check("IDirectSoundBuffer_SetCurrentPosition");
    if (!b)
        return E_INVALIDARG;
    gdl_ds_lock();
    if (dsj_replaying && b->playing) {
        /* Held for this frame's Play (rollback, above). */
        int h = dsh_find(b);
        if (h < 0 && dsh_n < (int)(sizeof(dsh) / sizeof(dsh[0]))) {
            h = dsh_n++;
            memset(&dsh[h], 0, sizeof(dsh[h]));
            dsh[h].b = b;
        }
        if (h >= 0) {
            dsh[h].frame = gdl_ds_frame;
            dsh[h].has_pos = 1;
            dsh[h].pos = dwPlayCursor;
            gdl_ds_unlock();
            return S_OK;
        }
    }
    apply_pos(b, dwPlayCursor);
    gdl_ds_unlock();
    return S_OK;
}

static void apply_pos(IDirectSoundBuffer *b, DWORD bytes_pos)
{
    if (bytes_to_frame(b, bytes_pos) != b->pos)
        gdl_ds_release(b);
    b->pos = bytes_to_frame(b, bytes_pos);
    b->frac = 0;
    if (b->pos >= b->frames)
        b->pos = 0;
    b->hist_ok = 0;
}

HRESULT WINAPI IDirectSoundBuffer_SetLoopRegion(LPDIRECTSOUNDBUFFER b, DWORD dwLoopStart, DWORD dwLoopLength)
{
    gdl_watch_check("IDirectSoundBuffer_SetLoopRegion");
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
    gdl_watch_check("IDirectSoundBuffer_SetVolume");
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
    gdl_watch_check("IDirectSoundBuffer_SetFrequency");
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
    gdl_watch_check("IDirectSoundBuffer_SetPitch");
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
    gdl_watch_check("IDirectSoundBuffer_SetHeadroom");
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
    gdl_watch_check("IDirectSoundBuffer_SetMixBins");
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
    gdl_watch_check("IDirectSoundBuffer_SetMixBinVolumes");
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
    gdl_watch_check("IDirectSoundBuffer_SetPosition");
    (void)x;
    (void)y;
    (void)z;
    (void)dwApply;
    return b ? S_OK : E_INVALIDARG;
}

HRESULT WINAPI IDirectSoundBuffer_SetVelocity(LPDIRECTSOUNDBUFFER b, FLOAT x, FLOAT y, FLOAT z, DWORD dwApply)
{
    gdl_watch_check("IDirectSoundBuffer_SetVelocity");
    (void)x;
    (void)y;
    (void)z;
    (void)dwApply;
    return b ? S_OK : E_INVALIDARG;
}

HRESULT WINAPI IDirectSoundBuffer_SetAllParameters(LPDIRECTSOUNDBUFFER b, LPCDS3DBUFFER pds3db, DWORD dwApply)
{
    gdl_watch_check("IDirectSoundBuffer_SetAllParameters");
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
