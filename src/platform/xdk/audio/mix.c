/* The software mixer behind DirectSound (docs/audio.md).
 *
 * Output is 48 kHz S16 stereo. Each voice is resampled with a windowed
 * sinc (below; linear interpolation on request) at a Q16 step and scaled
 * by Q16 gains, all integer once the kernel table is built, so the output
 * depends only on the calls the game made and the frames mixed.
 *
 * Under the fixed clock gdl_audio_frame mixes exactly 800 frames per game
 * frame into a ring that the SDL callback drains, so cursors and output
 * follow the frame count, not the device. With the real clock the SDL
 * callback mixes what it asks for.
 */
#include "audio_internal.h"

void gdl_watch_check(const char *where); /* xapi/file.c, GDL_READ_WATCH */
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
    b->hist_ok = 0;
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
        gdl_ds_note_end(b);
        b->pos = b->frac = 0;
        return 0;
    }
    return 1;
}

/* The resampler (docs/audio.md, "Resampling"): a 16-tap Kaiser-windowed
 * sinc (beta 6, cutoff 0.95 of the source's Nyquist) in 512 phases, Q14.
 * The game's voices are 12 kHz PCM and 24 kHz music, so most of what is
 * heard is upsampled 2x to 4x. Linear interpolation dulled the top of
 * that band by 4-5 dB and left its mirror images only 10-20 dB down, a
 * metallic fizz; this keeps the band flat to 0.4 of the source rate and
 * the images about 80 dB down. GDL_AUDIO_RESAMPLE=linear brings back the
 * old interpolation. Each phase's taps sum to exactly 1.0, so DC passes
 * unchanged, and a voice at 48 kHz with no pitch is copied as it is.
 *
 * Only what is heard changes: positions, cursors and status follow pos
 * and frac exactly as before, so nothing the game reads moves. */
#define PHASES 512
#define HALF (GDL_MIX_TAPS / 2)
static int16_t kernel[PHASES][GDL_MIX_TAPS];
static int use_sinc = -1;

static double bessel_i0(double x)
{
    double sum = 1.0, term = 1.0;
    int k;

    for (k = 1; k < 40; k++) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}

static void init_kernel(void)
{
    const double pi = 3.14159265358979323846, beta = 6.0, fc = 0.95;
    const char *e = gdl_setting("GDL_AUDIO_RESAMPLE");
    int p, j;

    use_sinc = !(e && strcmp(e, "linear") == 0);
    for (p = 0; p < PHASES; p++) {
        double h[GDL_MIX_TAPS], sum = 0.0;
        int isum = 0, big = 0;

        for (j = 0; j < GDL_MIX_TAPS; j++) {
            /* Tap j weighs source frame pos + j - 7, read at pos + p / PHASES. */
            double t = (double)(j - (HALF - 1)) - (double)p / PHASES;
            double x = fc * t, r = t / HALF, w;

            w = r * r < 1.0 ? bessel_i0(beta * sqrt(1.0 - r * r)) / bessel_i0(beta) : 0.0;
            h[j] = (x == 0.0 ? 1.0 : sin(pi * x) / (pi * x)) * fc * w;
            sum += h[j];
        }
        for (j = 0; j < GDL_MIX_TAPS; j++) {
            kernel[p][j] = (int16_t)floor(h[j] / sum * 16384.0 + 0.5);
            isum += kernel[p][j];
            if (kernel[p][j] > kernel[p][big])
                big = j;
        }
        kernel[p][big] = (int16_t)(kernel[p][big] + 16384 - isum);
    }
}

/* The frame that plays after `f`, or UINT32_MAX past a one-shot's end. */
static uint32_t next_frame(const IDirectSoundBuffer *b, uint32_t f)
{
    if (f == UINT32_MAX)
        return f;
    f++;
    if (b->looping && f >= b->loop_end_f)
        return b->loop_begin_f;
    return f < b->frames ? f : UINT32_MAX;
}

/* Shifts the next frame in play order into the window. */
static void push(IDirectSoundBuffer *b, int stereo)
{
    int w = b->hist_w, c;

    for (c = 0; c <= stereo; c++) {
        int16_t v = b->la == UINT32_MAX ? 0 : (int16_t)fetch(b, b->la, c);
        b->hist[c][w] = b->hist[c][w + GDL_MIX_TAPS] = v;
    }
    b->hist_w = (w + 1) % GDL_MIX_TAPS;
    b->la = next_frame(b, b->la);
}

/* Fills the window around pos: the frames before it as they lie in the
 * buffer (silence before the start), the ones after it in play order. */
static void refill(IDirectSoundBuffer *b, int stereo)
{
    int k, c;

    for (k = 0; k < HALF - 1; k++) {
        int64_t f = (int64_t)b->pos - (HALF - 1) + k;
        for (c = 0; c <= stereo; c++) {
            int16_t v = f < 0 ? 0 : (int16_t)fetch(b, (uint32_t)f, c);
            b->hist[c][k] = b->hist[c][k + GDL_MIX_TAPS] = v;
        }
    }
    b->hist_w = HALF - 1;
    b->la = b->pos;
    for (k = 0; k < HALF + 1; k++)
        push(b, stereo);
    b->hist_ok = 1;
}

/* One channel at pos + frac, in 1/16ths of a sample. */
static int32_t interp(const IDirectSoundBuffer *b, int c)
{
    const int16_t *s = &b->hist[c][b->hist_w];
    const int16_t *k = kernel[b->frac >> 7];
    int32_t sum = 0;
    int j;

    if (b->step == 65536 && b->frac == 0)
        return (int32_t)s[HALF - 1] * 16;
    for (j = 0; j < GDL_MIX_TAPS; j++)
        sum += (int32_t)s[j] * k[j];
    return (sum + (1 << 9)) >> 10;
}

/* A gain one frame nearer its target. The game sets a voice's volume and
 * pan with SetVolume and SetMixBinVolumes, which on the port took effect at
 * once: a moving sound whose pan flipped sides (AudioAng's pans behind the
 * listener set one bin near full scale) stepped the waveform by up to half
 * of full scale in a sample, a click. */
static int32_t ramp(int32_t cur, int32_t target)
{
    if (target > cur)
        return target - cur > GDL_MIX_RAMP ? cur + GDL_MIX_RAMP : target;
    return cur - target > GDL_MIX_RAMP ? cur - GDL_MIX_RAMP : target;
}

void gdl_ds_release(IDirectSoundBuffer *b)
{
    gdl_watch_check("ds_release");
    if (!b->playing)
        return;
    b->tail_l += b->last_l;
    b->tail_r += b->last_r;
    b->last_l = b->last_r = 0;
    b->fade = GDL_MIX_FADE;
}

/* The tails of cut-off sounds, falling to silence. */
static void mix_tail(IDirectSoundBuffer *b, int32_t *acc, int frames)
{
    int i;

    for (i = 0; i < frames && (b->tail_l || b->tail_r); i++) {
        acc[2 * i] += b->tail_l;
        acc[2 * i + 1] += b->tail_r;
        b->tail_l = (int32_t)(((int64_t)b->tail_l * GDL_MIX_TAIL) / 32768);
        b->tail_r = (int32_t)(((int64_t)b->tail_r * GDL_MIX_TAIL) / 32768);
    }
}

static void mix_voice(IDirectSoundBuffer *b, int32_t *acc, int frames)
{
    int i, stereo = b->channels == 2;

    if (!wrap(b))
        return;
    if (use_sinc && !b->hist_ok)
        refill(b, stereo);
    if (b->ramp_snap) {
        b->cur_l = b->gain_l;
        b->cur_r = b->gain_r;
        b->ramp_snap = 0;
        b->fade = GDL_MIX_FADE;
    }
    for (i = 0; i < frames; i++) {
        uint32_t end = b->looping ? b->loop_end_f : b->frames, adv;
        int32_t l, r;

        if (use_sinc) {
            l = interp(b, 0);
            r = stereo ? interp(b, 1) : l;
        } else {
            uint32_t next = b->pos + 1;
            int l0, l1;

            if (next >= end)
                next = b->looping ? b->loop_begin_f : b->pos;
            l0 = fetch(b, b->pos, 0);
            l1 = fetch(b, next, 0);
            l = l0 * 16 + (int32_t)(((int64_t)(l1 - l0) * (int32_t)b->frac) >> 12);
            if (stereo) {
                int r0 = fetch(b, b->pos, 1);
                int r1 = fetch(b, next, 1);
                r = r0 * 16 + (int32_t)(((int64_t)(r1 - r0) * (int32_t)b->frac) >> 12);
            } else {
                r = l;
            }
        }
        /* The accumulator keeps 4 bits below the output's last one, so a
         * quiet voice isn't truncated before the voices are summed. */
        if (b->cur_l != b->gain_l)
            b->cur_l = ramp(b->cur_l, b->gain_l);
        if (b->cur_r != b->gain_r)
            b->cur_r = ramp(b->cur_r, b->gain_r);
        l = (int32_t)(((int64_t)l * b->cur_l) >> 16);
        r = (int32_t)(((int64_t)r * b->cur_r) >> 16);
        if (b->fade > 0) {
            l = (int32_t)((int64_t)l * (GDL_MIX_FADE - b->fade) / GDL_MIX_FADE);
            r = (int32_t)((int64_t)r * (GDL_MIX_FADE - b->fade) / GDL_MIX_FADE);
            b->fade--;
        }
        acc[2 * i] += l;
        acc[2 * i + 1] += r;
        b->last_l = l;
        b->last_r = r;

        b->frac += b->step;
        adv = b->frac >> 16;
        b->pos += adv;
        b->frac &= 0xFFFF;
        if (use_sinc)
            while (adv--)
                push(b, stereo);
        if (b->pos >= end && !wrap(b)) {
            /* a one-shot ran out: whatever it ended on fades out */
            b->tail_l += b->last_l;
            b->tail_r += b->last_r;
            b->last_l = b->last_r = 0;
            return;
        }
    }
}

/* The output limiter (docs/audio.md, "Limiter"). With four players in a
 * boss fight the summed voices went past full scale on up to 1.3% of
 * samples, a hard clip. A stereo-linked peak limiter holds the output under
 * GDL_MIX_LIMIT instead: a frame that would go over sets the gain that
 * brings it to the ceiling at once (no look-ahead, so nothing is delayed),
 * and the gain comes back up with a 60 ms time constant. Below the
 * ceiling the mix passes unchanged. GDL_AUDIO_LIMIT=0 turns it off. */
#define GDL_MIX_LIMIT 30000
#define GDL_MIX_RELEASE 0.000347f /* 1 - exp(-1 / (0.06 * 48000)) */
static int use_limit = -1;
static float limit_gain = 1.0f;

void gdl_ds_limit(int on)
{
    use_limit = on;
    limit_gain = 1.0f;
}

static int setting_off(const char *name)
{
    const char *e = gdl_setting(name);
    return e && *e && strcmp(e, "0") == 0;
}

static void limit(int32_t *l, int32_t *r)
{
    int32_t al = *l < 0 ? -*l : *l, ar = *r < 0 ? -*r : *r;
    float peak = (float)(al > ar ? al : ar);

    if (peak * limit_gain > GDL_MIX_LIMIT)
        limit_gain = GDL_MIX_LIMIT / peak;
    else if (limit_gain < 1.0f) {
        limit_gain += (1.0f - limit_gain) * GDL_MIX_RELEASE;
        if (limit_gain > 0.9999f)
            limit_gain = 1.0f;
    }
    if (limit_gain < 1.0f) {
        *l = (int32_t)lrintf((float)*l * limit_gain);
        *r = (int32_t)lrintf((float)*r * limit_gain);
    }
}

/* Mixes `frames` stereo frames; call under the lock. */
static void mix_frames(int16_t *out, int frames)
{
    gdl_watch_check("mix");
    int32_t acc[2 * 512];
    IDirectSoundBuffer *b;

    while (frames > 0) {
        int n = frames > 512 ? 512 : frames, i;

        if (use_sinc < 0)
            init_kernel();
        memset(acc, 0, sizeof(int32_t) * 2 * (size_t)n);
        for (b = voices; b; b = b->next) {
            if (b->tail_l || b->tail_r)
                mix_tail(b, acc, n);
            if (b->playing && b->data && b->step)
                mix_voice(b, acc, n);
        }
        if (use_limit < 0)
            use_limit = !setting_off("GDL_AUDIO_LIMIT");
        for (i = 0; i < 2 * n; i += 2) {
            int32_t l = (acc[i] + 8) >> 4, r = (acc[i + 1] + 8) >> 4;

            if (use_limit)
                limit(&l, &r);
            out[i] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
            out[i + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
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

    if (use_sinc < 0)
        init_kernel();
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
        uint32_t adv;
        if (ring_count < HALF + 1) {
            dry++;
            primed = 0;
            break;
        }
        /* The resampler's kernel over the ring: linear interpolation here
         * swept the treble up and down as rd_frac drifted (down 8 dB at
         * 18 kHz halfway between frames). The frames before ring_read are
         * ones already played, still in the ring. */
        for (int c = 0; c < 2; c++) {
            const int16_t *k = kernel[rd_frac >> 7];
            int32_t sum = 0, v;
            if (!use_sinc) {
                int32_t a = ring[2 * ring_read + c], b = ring[2 * ((ring_read + 1) % RING_FRAMES) + c];
                out[2 * i + c] = (int16_t)(a + (((b - a) * (int32_t)rd_frac) >> 16));
                continue;
            }
            for (int j = 0; j < GDL_MIX_TAPS; j++)
                sum += (int32_t)ring[2 * ((ring_read + RING_FRAMES - (HALF - 1) + j) % RING_FRAMES) + c] * k[j];
            v = (sum + (1 << 13)) >> 14;
            out[2 * i + c] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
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

/* Set while a netplay console catches up (src/game/netstate.c): the mix
 * runs as ever, so the game's sound keeps its time, and plays silence. */
volatile int gdl_audio_mute;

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
    if (gdl_audio_mute)
        memset(stream, 0, (size_t)len);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24);
}

/* GDL_AUDIO_DUMP=<file.wav> (fixed clock): every frame the game mixed, as
 * a 48 kHz 16-bit stereo WAV, whether or not a device plays it, so the
 * same run gives the same file. The header is rewritten each frame, so the
 * file is whole whenever the game stops. */
static void dump(const int16_t *s, uint32_t n)
{
    static FILE *f;
    static int tried;
    static uint32_t bytes;
    uint8_t h[44];
    uint32_t i;

    if (!tried) {
        const char *p = gdl_setting("GDL_AUDIO_DUMP");
        tried = 1;
        if (p && *p && !(f = fopen(p, "wb")))
            fprintf(stderr, "gdl: audio: can't write %s\n", p);
    }
    if (!f || bytes > 0x7FFFFFFFu)
        return;
    memcpy(h, "RIFF....WAVEfmt ", 16);
    put32(h + 16, 16);
    put32(h + 20, 1 | (2u << 16)); /* PCM, 2 channels */
    put32(h + 24, GDL_MIX_RATE);
    put32(h + 28, GDL_MIX_RATE * 4);
    put32(h + 32, 4 | (16u << 16)); /* 4-byte frames, 16 bits */
    memcpy(h + 36, "data", 4);
    fseek(f, 44 + (long)bytes, SEEK_SET);
    for (i = 0; i < 2 * n; i++) {
        uint8_t b[2] = {(uint8_t)s[i], (uint8_t)((uint16_t)s[i] >> 8)};
        fwrite(b, 1, 2, f);
    }
    bytes += 4 * n;
    put32(h + 4, 36 + bytes);
    put32(h + 40, bytes);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, sizeof(h), f);
    fflush(f);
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
    gdl_capture_audio(buf, n);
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
    dump(buf, n);
}
