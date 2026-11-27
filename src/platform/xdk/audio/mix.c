/* The software mixer behind DirectSound (docs/audio.md).
 *
 * Output is 48 kHz S16 stereo. Each voice is resampled with linear
 * interpolation in Q16 fixed point and scaled by Q16 gains, all integer,
 * so the output depends only on the calls the game made and the frames
 * mixed.
 *
 * Under the fixed clock gdl_audio_frame mixes exactly 800 frames per game
 * frame into a ring that the SDL callback drains, so cursors and output
 * follow the frame count, not the device. With the real clock the SDL
 * callback mixes what it asks for.
 */
#include "audio_internal.h"
#include "gdl_platform.h"

#include <SDL_atomic.h>
#include <SDL_timer.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static SDL_SpinLock lock;
static IDirectSoundBuffer *voices;
static uint64_t mixed_frames;

/* Fixed-clock ring of stereo frames. When nothing drains it (headless runs
 * go faster than real time) the oldest frames are dropped. */
#define RING_FRAMES 16384
static int16_t ring[RING_FRAMES * 2];
static uint32_t ring_read, ring_count;

void gdl_ds_lock(void)
{
    SDL_AtomicLock(&lock);
}

void gdl_ds_unlock(void)
{
    SDL_AtomicUnlock(&lock);
}

void gdl_ds_link(IDirectSoundBuffer *b)
{
    b->prev = NULL;
    b->next = voices;
    if (voices)
        voices->prev = b;
    voices = b;
}

void gdl_ds_unlink(IDirectSoundBuffer *b)
{
    if (b->prev)
        b->prev->next = b->next;
    else if (voices == b)
        voices = b->next;
    if (b->next)
        b->next->prev = b->prev;
    b->prev = b->next = NULL;
}

uint64_t gdl_ds_mixed_frames(void)
{
    uint64_t n;

    gdl_ds_lock();
    n = mixed_frames;
    gdl_ds_unlock();
    return n;
}

int32_t gdl_ds_gain_q16(LONG hundredths_db)
{
    if (hundredths_db <= DSBVOLUME_MIN)
        return 0;
    if (hundredths_db >= 0)
        return 65536;
    return (int32_t)(65536.0 * pow(10.0, (double)hundredths_db / 2000.0) + 0.5);
}

static uint32_t bytes_to_frames(const IDirectSoundBuffer *b, DWORD bytes)
{
    if (!b->block)
        return 0;
    if (b->tag == WAVE_FORMAT_XBOX_ADPCM)
        return (uint32_t)(bytes / b->block) * GDL_XBOX_ADPCM_SAMPLES;
    return (uint32_t)(bytes / b->block);
}

void gdl_ds_update(IDirectSoundBuffer *b)
{
    DWORD rate = b->frequency ? b->frequency : b->format_rate;
    int32_t c;

    b->frames = b->data ? bytes_to_frames(b, b->bytes) : 0;
    b->step = (uint32_t)(((uint64_t)rate << 16) / GDL_MIX_RATE);

    b->loop_begin_f = bytes_to_frames(b, b->loop_start);
    b->loop_end_f = b->loop_length ? bytes_to_frames(b, b->loop_start + b->loop_length) : b->frames;
    if (b->loop_end_f > b->frames)
        b->loop_end_f = b->frames;
    if (b->loop_begin_f >= b->loop_end_f)
        b->loop_begin_f = 0;

    /* Mix bins: front left, front right, centre at -3 dB to both. The
     * voice's headroom comes off every bin, as the XDK's SetVolume and
     * ConvertVolumeValues take it. */
    c = gdl_ds_gain_q16(b->volume - b->headroom + b->bin_volume[2]);
    c = (int32_t)(((int64_t)c * 46341) >> 16);
    b->gain_l = gdl_ds_gain_q16(b->volume - b->headroom + b->bin_volume[0]) + c;
    b->gain_r = gdl_ds_gain_q16(b->volume - b->headroom + b->bin_volume[1]) + c;

    if (b->pos >= b->frames)
        b->pos = b->frac = 0;
    b->cache_block[0] = b->cache_block[1] = -1;
}

/* One source sample. */
static int fetch(IDirectSoundBuffer *b, uint32_t frame, int ch)
{
    const uint8_t *p;

    if (b->tag == WAVE_FORMAT_XBOX_ADPCM) {
        int32_t blk = (int32_t)(frame / GDL_XBOX_ADPCM_SAMPLES);
        int slot;

        if (b->cache_block[0] == blk)
            slot = 0;
        else if (b->cache_block[1] == blk)
            slot = 1;
        else {
            slot = b->cache_next;
            b->cache_next ^= 1;
            gdl_xbox_adpcm_decode(b->data + (size_t)blk * b->block, b->channels, b->cache[slot]);
            b->cache_block[slot] = blk;
        }
        return b->cache[slot][(frame % GDL_XBOX_ADPCM_SAMPLES) * b->channels + ch];
    }
    p = b->data + (size_t)frame * b->block;
    if (b->bits == 8)
        return ((int)p[ch] - 128) * 256;
    p += 2 * ch;
    return (int16_t)(p[0] | (p[1] << 8));
}

/* Keeps the position inside the buffer, so the cursors read back wrapped:
 * a looping voice wraps into its loop region, a one-shot that reached the
 * end stops and rewinds. Returns 0 once stopped. */
static int wrap(IDirectSoundBuffer *b)
{
    uint32_t end = b->looping ? b->loop_end_f : b->frames;

    if (b->looping && b->pos >= end && end > b->loop_begin_f)
        b->pos = b->loop_begin_f + (b->pos - end) % (end - b->loop_begin_f);
    if (b->pos >= end) {
        b->playing = b->looping = 0;
        b->pos = b->frac = 0;
        return 0;
    }
    return 1;
}

static void mix_voice(IDirectSoundBuffer *b, int32_t *acc, int frames)
{
    int i, stereo = b->channels == 2;

    if (!wrap(b))
        return;
    for (i = 0; i < frames; i++) {
        uint32_t end = b->looping ? b->loop_end_f : b->frames;
        uint32_t next = b->pos + 1;
        int l0, l1, l, r;

        if (next >= end)
            next = b->looping ? b->loop_begin_f : b->pos;

        l0 = fetch(b, b->pos, 0);
        l1 = fetch(b, next, 0);
        l = l0 + (int)(((int64_t)(l1 - l0) * (int32_t)b->frac) >> 16);
        if (stereo) {
            int r0 = fetch(b, b->pos, 1);
            int r1 = fetch(b, next, 1);
            r = r0 + (int)(((int64_t)(r1 - r0) * (int32_t)b->frac) >> 16);
        } else {
            r = l;
        }
        acc[2 * i] += (int32_t)(((int64_t)l * b->gain_l) >> 16);
        acc[2 * i + 1] += (int32_t)(((int64_t)r * b->gain_r) >> 16);

        b->frac += b->step;
        b->pos += b->frac >> 16;
        b->frac &= 0xFFFF;
        if (b->pos >= end && !wrap(b))
            return;
    }
}

/* Mixes `frames` stereo frames; call under the lock. */
static void mix_frames(int16_t *out, int frames)
{
    int32_t acc[2 * 512];
    IDirectSoundBuffer *b;

    while (frames > 0) {
        int n = frames > 512 ? 512 : frames, i;

        memset(acc, 0, sizeof(int32_t) * 2 * (size_t)n);
        for (b = voices; b; b = b->next)
            if (b->playing && b->data && b->step)
                mix_voice(b, acc, n);
        for (i = 0; i < 2 * n; i++) {
            int32_t v = acc[i];
            out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        mixed_frames += (uint64_t)n;
        out += 2 * n;
        frames -= n;
    }
}

/* The cushion (docs/audio.md, "Netplay"): in a netplay session every frame
 * can wait for another console's pads, and the ring holds barely one
 * frame, so a wait of a few milliseconds left the device nothing to play
 * and the sound sputtered on every console at once. In a session the
 * device starts only once the ring holds CUSHION_MS, plays it a hair
 * faster or slower (at most 0.5%, which no one hears) to keep it there,
 * and after running dry waits for the whole cushion again: one clean gap
 * instead of crackle. GDL_AUDIO_CUSHION_MS sets it (0: none, as outside a
 * session). */
#define CUSHION_MS 70
#define RATE_SPAN 328 /* 0.5% of 1.0 in Q16 */
static int primed;
static uint32_t rd_frac;           /* Q16 between ring_read and the next frame */
static volatile unsigned long dry; /* times the ring ran dry */

unsigned long gdl_audio_dry_count(void)
{
    return dry;
}

static uint32_t cushion_frames(void)
{
    static int ms = -1;
    if (ms < 0) {
        const char *e = gdl_setting("GDL_AUDIO_CUSHION_MS");
        ms = e && *e ? atoi(e) : -2;
        if (ms > 500)
            ms = 500;
    }
    if (ms == -2)
        return gdl_config.net ? GDL_MIX_RATE / 1000 * CUSHION_MS : 0;
    return ms > 0 ? GDL_MIX_RATE / 1000 * (uint32_t)ms : 0;
}

/* From the ring at a rate that keeps it near `target` frames. */
static int drain_cushioned(int16_t *out, int frames, uint32_t target)
{
    int32_t err = (int32_t)ring_count - (int32_t)target, adj;
    uint32_t step;
    int i;

    if (!primed) {
        if (ring_count < target)
            return 0;
        primed = 1;
        rd_frac = 0;
    }
    adj = (int32_t)((int64_t)err * RATE_SPAN / (int32_t)target);
    adj = adj > RATE_SPAN ? RATE_SPAN : adj < -RATE_SPAN ? -RATE_SPAN : adj;
    step = (uint32_t)(65536 + adj);
    for (i = 0; i < frames; i++) {
        uint32_t nx = (ring_read + 1) % RING_FRAMES, adv;
        if (ring_count < 2) {
            dry++;
            primed = 0;
            break;
        }
        for (int c = 0; c < 2; c++) {
            int32_t a = ring[2 * ring_read + c], b = ring[2 * nx + c];
            out[2 * i + c] = (int16_t)(a + (((b - a) * (int32_t)rd_frac) >> 16));
        }
        rd_frac += step;
        adv = rd_frac >> 16;
        rd_frac &= 0xFFFF;
        if (adv > ring_count)
            adv = ring_count;
        ring_read = (ring_read + adv) % RING_FRAMES;
        ring_count -= adv;
    }
    return i;
}

void gdl_audio_mix(void *stream, int len)
{
    int16_t *out = (int16_t *)stream;
    int frames = len / 4, i;

    gdl_ds_lock();
    if (gdl_config.fixed_clock && cushion_frames()) {
        i = drain_cushioned(out, frames, cushion_frames());
    } else if (gdl_config.fixed_clock) {
        for (i = 0; i < frames && ring_count; i++) {
            out[2 * i] = ring[2 * ring_read];
            out[2 * i + 1] = ring[2 * ring_read + 1];
            ring_read = (ring_read + 1) % RING_FRAMES;
            ring_count--;
        }
        if (i < frames && frames > 0)
            dry++;
    } else {
        mix_frames(out, frames);
        i = frames;
    }
    gdl_ds_unlock();
    /* An underrun (or a stray odd tail) plays silence. */
    memset((uint8_t *)stream + (size_t)i * 4, 0, (size_t)len - (size_t)i * 4);
}

void gdl_audio_frame(void)
{
    /* 800 frames for the default 1/60 s step, 1632 for netplay's 34 ms. */
    static int16_t buf[GDL_MIX_RATE / 10 * 2];
    uint64_t step = gdl_clock_frame_us();
    uint32_t i, w, n = step ? (uint32_t)(GDL_MIX_RATE * step / 1000000u) : GDL_MIX_FRAMES_PER_FRAME;

    if (!gdl_config.fixed_clock)
        return;
    {
        /* How often the device ran dry, now and then (sessions, or with
         * GDL_AUDIO_CUSHION_MS set): each is a gap or a crackle heard. */
        static unsigned long said;
        static uint64_t last;
        uint64_t t = SDL_GetTicks64();
        if (dry != said && t - last >= 2000 && (gdl_config.net || gdl_setting("GDL_AUDIO_CUSHION_MS"))) {
            printf("gdl: audio: the sound ran dry %lu times so far (cushion %u ms)\n", dry,
                   (unsigned)(cushion_frames() * 1000u / GDL_MIX_RATE));
            fflush(stdout);
            said = dry;
            last = t;
        }
    }
    if (n > GDL_MIX_RATE / 10)
        n = GDL_MIX_RATE / 10;
    gdl_ds_lock();
    mix_frames(buf, n);
    for (i = 0; i < n; i++) {
        if (ring_count == RING_FRAMES) {
            ring_read = (ring_read + 1) % RING_FRAMES;
            ring_count--;
        }
        w = (ring_read + ring_count) % RING_FRAMES;
        ring[2 * w] = buf[2 * i];
        ring[2 * w + 1] = buf[2 * i + 1];
        ring_count++;
    }
    gdl_ds_unlock();
}
