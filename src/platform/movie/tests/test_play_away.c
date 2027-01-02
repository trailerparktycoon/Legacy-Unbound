/* The movie player (play.c) when its loop stands still for a while: Home on
 * Android stops the game and its sound inside a frame end and the clock runs
 * on. The movie must go on where it was, with no picture dropped, and end
 * when it is over. Also a movie whose sound stops for good: timed by the
 * clock, and over with its last picture. Fakes for the decoder, the clock,
 * the sound and the picture; no game files, no window. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gdl_movie.h"
#include "gdl_net.h"
#include "gdl_platform.h"
#include "xdk/d3d8.h"
#include "xdk/dsound.h"
#include "xdk/xapi.h"

#define RATE 44100
#define PICTURES 255 /* 8.5 s at 30 fps, as MIDWAY */
#define MOVIE_US 8500000
#define PASS_US 16667

static uint64_t clock_us, away_total;
static int64_t sound_us;      /* how long the sound has played */
static int64_t sound_wait;    /* it starts again this long after a stop */
static int passes, away_pass, sound_dead_pass, no_device;
static int slow_from, slow_every; /* passes that take slow_us while the sound plays on */
static uint64_t slow_us;
static uint64_t sound_frames;  /* written to the ring */
static double lag_s;           /* the most the sound came late for its picture */
static uint64_t away_us;
static int next_pic, shown_pics;
static int64_t audio_taken;
static uint8_t ring[RATE * 4 * 2];
static uint32_t texels[4];

static uint64_t fake_clock_us(void) { return clock_us; }
static uint64_t fake_vsync_us(void) { return PASS_US; }
static const char *fake_setting(const char *name) { (void)name; return "1"; }
static FILE *fake_fopen(const char *path, const char *mode) { (void)path; (void)mode; return tmpfile(); }

static void fake_swap(void)
{
    clock_us += PASS_US;
    passes++;
    /* The mixer moves the sound on in steps of about 21 ms, so some passes
     * see it stand still: here, the one that goes away. (When it had just
     * moved, the old player took the time away as sound played.) */
    if (passes == away_pass)
        ;
    else if (sound_wait > 0)
        sound_wait -= PASS_US;
    else if (!sound_dead_pass || passes < sound_dead_pass)
        sound_us += PASS_US;
    if (slow_from && passes >= slow_from && (passes - slow_from) % slow_every == 0) {
        clock_us += slow_us;
        if (!sound_dead_pass || passes < sound_dead_pass)
            sound_us += (int64_t)slow_us;
    }
    if (passes == away_pass) { /* Home: the clock runs on, the sound doesn't */
        clock_us += away_us;
        away_total += away_us;
        sound_wait = 200000;
    }
}

static HRESULT fake_position(LPDWORD play)
{
    *play = (DWORD)((uint64_t)sound_us * RATE / 1000000u % RATE * 4);
    return S_OK;
}

/* The player writes on from where the sound is when it has run dry: the
 * ring's place is then ahead of all that was written, and the rest of the
 * sound comes that much after its picture. */
static HRESULT fake_lock(DWORD at, DWORD n, void **p1, DWORD *b1)
{
    double lag = (double)((at / 4 + RATE - sound_frames % RATE) % RATE) / RATE;

    sound_frames += n / 4;
    if (lag > lag_s)
        lag_s = lag;
    *p1 = ring;
    *b1 = n <= sizeof(ring) ? n : (DWORD)sizeof(ring);
    return S_OK;
}

static HRESULT fake_lockrect(D3DLOCKED_RECT *lr)
{
    lr->pBits = texels;
    lr->Pitch = 8;
    return S_OK;
}

static D3DTexture fake_tex;
static D3DSurface fake_surf;
static IDirectSoundBuffer *fake_buf(void) { return (IDirectSoundBuffer *)(void *)ring; }

#define gdl_clock_us fake_clock_us
#define gdl_clock_vsync_us fake_vsync_us
#define gdl_setting fake_setting
#define gdl_fopen fake_fopen
#define gdl_net_active() 0
#define DirectSoundCreateBuffer(d, b) (*(b) = no_device ? NULL : fake_buf(), S_OK)
#define IDirectSoundBuffer_GetCurrentPosition(b, p, w) fake_position(p)
#define IDirectSoundBuffer_Lock(b, o, n, p1, b1, p2, b2, f) fake_lock(o, n, p1, b1)
#define IDirectSoundBuffer_Unlock(b, p1, b1, p2, b2) ((void)0)
#define IDirectSoundBuffer_Play(b, x, y, f) ((void)0)
#define IDirectSoundBuffer_Stop(b) ((void)0)
#define IDirectSoundBuffer_Release(b) ((void)0)
#define D3DDevice_CreateTexture(w, h, l, u, f, p, t) (*(t) = &fake_tex, S_OK)
#define D3DTexture_GetSurfaceLevel(t, l, s) (*(s) = &fake_surf, S_OK)
#define D3DTexture_LockRect(t, l, lr, r, f) ((void)(t), fake_lockrect(lr))
#define D3DDevice_UpdateOverlay(s, a, b, c, d) ((void)(a), (void)(b), (void)shown_pics++)
#define D3DDevice_EnableOverlay(on) ((void)0)
#define D3DDevice_Clear(a, b, c, d, e, f) ((void)0)
#define D3DDevice_BlockUntilVerticalBlank() ((void)0)
#define D3DResource_Release(r) ((void)0)
#define D3DDevice_Swap(f) fake_swap()
#include "../play.c"

void ReadControls(void) {}
void ControlsUpdate(void) {}
int any_level(int mask) { (void)mask; return 0; }

/* The decoder: everything read already, so a fill only says whether
 * anything is left, as the real one does at the end of the file. */
int gdl_movie_available(void) { return 1; }
GdlMovie *gdl_movie_open(FILE *f, const char *name)
{
    (void)name;
    if (f)
        fclose(f);
    return (GdlMovie *)(void *)texels;
}
void gdl_movie_close(GdlMovie *m) { (void)m; }
void gdl_movie_info(const GdlMovie *m, GdlMovieInfo *info)
{
    (void)m;
    info->width = info->height = 2;
    info->fps = 30.0;
    info->sample_rate = RATE;
    info->duration_us = MOVIE_US;
}
int gdl_movie_audio_waiting(const GdlMovie *m)
{
    (void)m;
    return (int)((int64_t)MOVIE_US * RATE / 1000000 - audio_taken);
}
int gdl_movie_fill(GdlMovie *m, int a, int v)
{
    (void)a;
    (void)v;
    return next_pic == PICTURES && gdl_movie_audio_waiting(m) == 0 ? -1 : 0;
}
int gdl_movie_peek_video(const GdlMovie *m, int i, int64_t *t)
{
    (void)m;
    if (next_pic + i >= PICTURES)
        return 0;
    if (t)
        *t = (int64_t)(next_pic + i) * 1000000 / 30;
    return 1;
}
int gdl_movie_take_video(GdlMovie *m, uint32_t *t, int pitch)
{
    (void)m;
    (void)t;
    (void)pitch;
    next_pic++;
    return 0;
}
int gdl_movie_take_audio(GdlMovie *m, int16_t *out, int n)
{
    int left = gdl_movie_audio_waiting(m);

    if (n > left)
        n = left;
    memset(out, 0, (size_t)n * 4);
    audio_taken += n;
    return n;
}
void gdl_movie_stats(const GdlMovie *m, int *n, int64_t *d, int64_t *c) { (void)m; *n = PICTURES; *d = *c = 0; }

/* One movie; 1 if it went wrong. most_dropped: pictures it may drop. */
static int play(const char *what, int away_at, uint64_t away, int dead_at, int most_dropped)
{
    uint64_t start;
    double took;
    int ok;

    clock_us = start = 5000000;
    away_total = 0;
    sound_us = sound_wait = 0;
    passes = next_pic = shown_pics = 0;
    audio_taken = 0;
    sound_frames = 0;
    lag_s = 0;
    away_pass = away_at;
    away_us = away;
    sound_dead_pass = dead_at;
    PlayVQMovie("test");
    took = (double)(clock_us - start - away_total) / 1e6;
    ok = PICTURES - shown_pics <= most_dropped && took > 8.0 && took < (slow_every == 1 ? 11.5 : 9.0);
    printf("play_away: %s: %d of %d pictures, %.2f s without the time away, sound at most %.2f s late: %s\n", what,
           shown_pics, PICTURES, took, lag_s, ok ? "ok" : "FAIL");
    return !ok;
}

int main(void)
{
    int bad = 0;

    bad |= play("played through", 0, 0, 0, 0);
    bad |= play("away 2.5 s at the start", 2, 2500000, 0, 0);
    bad |= play("away 2.5 s in the middle", 240, 2500000, 0, 0);
    bad |= play("away 2.5 s near the end", 480, 2500000, 0, 0);
    bad |= play("away 5 minutes", 240, 300000000, 0, 0);
    bad |= play("away 0.4 s", 240, 400000, 0, 0);
    bad |= play("a slow pass, 0.15 s: late pictures dropped", 240, 150000, 0, 5);
    bad |= play("the sound stops for good", 0, 0, 240, 20);
    /* No sound device: the ring's place never moves. And no ring at all. */
    bad |= play("no sound device", 0, 0, 1, 20);
    no_device = 1;
    bad |= play("no sound buffer", 0, 0, 0, 0);
    no_device = 0;
    /* Nobody left, but a read took long (a card): the sound plays on. */
    slow_from = 120;
    slow_every = 1000;
    slow_us = 220000;
    bad |= play("one read of 0.22 s", 0, 0, 0, 8);
    slow_us = 600000;
    bad |= play("one read of 0.6 s", 0, 0, 0, 20);
    slow_every = 30;
    slow_us = 220000;
    bad |= play("a read of 0.22 s twice a second", 0, 0, 0, PICTURES / 2);
    slow_every = 1;
    bad |= play("every pass 0.22 s", 0, 0, 0, PICTURES);
    slow_us = 300000;
    bad |= play("every pass 0.3 s", 0, 0, 0, PICTURES);
    bad |= play("every pass 0.3 s, no sound device", 0, 0, 1, PICTURES);
    no_device = 1;
    bad |= play("every pass 0.3 s, no sound buffer", 0, 0, 0, PICTURES);
    no_device = 0;
    printf("play_away: %s\n", bad ? "FAIL" : "ok");
    return bad;
}
