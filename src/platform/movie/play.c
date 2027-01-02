/* PlayVQMovie, the game's one call into its movie player (attract.c for
 * the attract loop, auxscreen_2.c for the intro, ending and level movies,
 * main.c for its movie test), for the 64-bit builds (docs/movies.md).
 *
 * The port's own player in place of the decomp's Xbox one, which is left
 * out of these builds (src/game/switch_skip.txt). It keeps what the game
 * sees of the original:
 *
 * - D:\MOVIES\<name>.wmv is played; a movie that can't be opened or
 *   decoded returns at once, as the original did when its decoder failed.
 * - It returns at once, playing nothing, while any player holds one of the
 *   buttons that stop a movie (MOVIE_SKIP_START below); while it plays,
 *   those or the second group (MOVIE_SKIP) end it. The buttons are read
 *   through the game's own ReadControls, ControlsUpdate and any_level, so
 *   remapped buttons and the Switch's button positions skip a movie
 *   exactly as they steer the game.
 * - The picture goes through the D3D overlay (EnableOverlay and
 *   UpdateOverlay with a 640x480 destination), which the GL layer shows in
 *   place of the frame, 4:3, pillarboxed in a wider window. At the end the
 *   back buffer is cleared, presented and cleared again, and the overlay
 *   turned off.
 *
 * Timing: one D3D Swap per pass, each a platform frame end (events, pads,
 * the clock, and the fixed clock's mixing), and a picture is shown once
 * the sound has played up to its time: the audio position is the clock,
 * carried on by the platform clock between the mixer's steps. With no
 * sound, or sound that stops moving, the platform clock alone. Under the
 * fixed clock (headless runs) a run is the same frame for frame.
 *
 * A pass that took over a fifth of a second is time away (Home on Android,
 * where the game and its sound stop inside the pass; a window being dragged
 * on Windows): the movie's clock skips all of it but one frame, and the
 * movie goes on where it was. Not when pass after pass is that slow: then
 * late pictures are dropped as ever and the movie still ends on time.
 *
 * GDL_MOVIES (gdl.ini [video] movies): 1 plays the movies, 0 skips them,
 * and a comma-separated list of names plays only those (movieA1,opening).
 * Headless runs skip them unless GDL_MOVIES says otherwise: pad scripts
 * and frame-counted tests expect the game straight after a movie call, as
 * the port has always run.
 *
 * LAN and online games play them too, in lockstep (include/gdl_net.h):
 * each pass is a lockstep frame, so a skip by any player ends the movie on
 * every console at the same frame. A console that reaches the movie's end
 * (or doesn't play it: movies off, no file, no decoder) shows the last
 * picture, or black, until every console is done, and they all go on to
 * the game on the same frame. A headless session without GDL_MOVIES skips
 * them at once, as before, so its frame counts stay as they were. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL_timer.h>

#include "gdl_movie.h"
#include "gdl_net.h"
#include "gdl_platform.h"
#include "xdk/d3d8.h"
#include "xdk/dsound.h"
#include "xdk/xapi.h"

/* The game's (the decomp's controls.c). */
void ReadControls(void);
void ControlsUpdate(void);
int any_level(int mask);

/* Buttons that stop a movie before it starts, and that end one (any_level). */
#define MOVIE_SKIP_START (0x2000000 | 0x8000000 | 0x4000000 | 0x1000000 | 0x40000)
#define MOVIE_SKIP (MOVIE_SKIP_START | 0x100000 | 0x200000 | 0x400000 | 0x800000)

#define AUDIO_AHEAD_MS 250    /* sound written ahead of the play cursor */
#define AUDIO_RING_MS 1000    /* the looping buffer it is written into */
#define AUDIO_STALL_US 500000 /* no progress for this long: the clock alone */
#define AUDIO_CARRY_US 100000 /* how far the clock carries the audio position */
#define AWAY_US 200000        /* a pass that took longer: time away */
#define AWAY_PASSES 3         /* more of them in a row: a slow machine, not away */

/* s: GDL_MOVIES, or in a session the session's (the host's). */
static int movies_on(const char *name, const char *s)
{
    size_t n = strlen(name);

    if (!s || !*s)
        return !gdl_config.headless;
    if ((s[0] == '0' || s[0] == '1') && s[1] == '\0')
        return s[0] == '1';
    /* A list of names (GDL_MOVIES=movieA1,opening, a test's way of playing
     * only those): any case, no extension. */
    while (*s) {
        const char *e = strchr(s, ',');
        size_t len = e ? (size_t)(e - s) : strlen(s);
        size_t i;

        for (i = 0; i < len && i < n && (name[i] | 0x20) == (s[i] | 0x20); i++) {
        }
        if (len == n && i == n)
            return 1;
        s += len;
        if (*s == ',')
            s++;
    }
    return 0;
}

static int skip_held(int mask)
{
    return any_level(mask) != 0;
}

/* The movie's sound: a looping DirectSound buffer at the file's own rate
 * (the mixer resamples it), written ahead of its play cursor. */
typedef struct {
    LPDIRECTSOUNDBUFFER buf;
    int rate;
    DWORD bytes;        /* the ring's size */
    DWORD last_play;    /* the play cursor at the last look */
    uint64_t played;    /* frames played since the start */
    uint64_t written;   /* frames written (sound or silence) */
    uint64_t sound_end; /* where the movie's own sound ends, in frames */
    int underruns;
} MovieSound;

static int sound_open(MovieSound *s, int rate)
{
    WAVEFORMATEX wf;
    DSBUFFERDESC d;

    memset(s, 0, sizeof(*s));
    /* WMA starts at 8,000 Hz. Less is a damaged file: under 10 Hz there would
     * be no whole frame to write at a time, and sound_feed would never end. */
    if (rate < 1000)
        return -1;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = (DWORD)rate;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = (DWORD)rate * 4;
    memset(&d, 0, sizeof(d));
    d.dwSize = sizeof(d);
    d.dwBufferBytes = (DWORD)((uint64_t)rate * AUDIO_RING_MS / 1000) * 4;
    d.lpwfxFormat = &wf;
    if (DirectSoundCreateBuffer(&d, &s->buf) != S_OK || !s->buf)
        return -1;
    s->rate = rate;
    s->bytes = d.dwBufferBytes;
    return 0;
}

/* Frames played so far, from the play cursor's movement. */
static void sound_update(MovieSound *s)
{
    DWORD play = 0;

    if (!s->buf)
        return;
    IDirectSoundBuffer_GetCurrentPosition(s->buf, &play, NULL);
    s->played += ((play + s->bytes - s->last_play) % s->bytes) / 4;
    s->last_play = play;
    if (s->played > s->written) {
        /* It played past what was written (the decoder fell behind):
         * write on from where it is now. */
        s->underruns++;
        s->written = s->played;
    }
}

/* Writes n frames (silence for NULL) at the write position. */
static void sound_write(MovieSound *s, const int16_t *pcm, int n)
{
    DWORD off = (DWORD)((s->written * 4) % s->bytes);
    void *p1 = NULL, *p2 = NULL;
    DWORD b1 = 0, b2 = 0;

    if (n <= 0 || IDirectSoundBuffer_Lock(s->buf, off, (DWORD)n * 4, &p1, &b1, &p2, &b2, 0) != S_OK)
        return;
    if (pcm) {
        memcpy(p1, pcm, b1);
        if (p2 && b2)
            memcpy(p2, (const uint8_t *)pcm + b1, b2);
    } else {
        memset(p1, 0, b1);
        if (p2 && b2)
            memset(p2, 0, b2);
    }
    IDirectSoundBuffer_Unlock(s->buf, p1, b1, p2, b2);
    s->written += (uint64_t)n;
}

/* Keeps AUDIO_AHEAD_MS written ahead: the movie's sound while it has
 * some, then silence, so the ring never plays an old stretch again. */
static void sound_feed(MovieSound *s, GdlMovie *m, int16_t *tmp, int tmp_frames)
{
    uint64_t ahead;

    if (!s->buf)
        return;
    ahead = (uint64_t)s->rate * AUDIO_AHEAD_MS / 1000;
    while (s->written < s->played + ahead) {
        int want = (int)(s->played + ahead - s->written), got;

        if (want > tmp_frames)
            want = tmp_frames;
        if (gdl_movie_audio_waiting(m) < want)
            gdl_movie_fill(m, want, 0);
        got = gdl_movie_take_audio(m, tmp, want);
        if (got > 0) {
            sound_write(s, tmp, got);
            s->sound_end = s->written;
        } else {
            sound_write(s, NULL, want); /* the file has no more sound */
        }
    }
}

static void sound_close(MovieSound *s)
{
    if (!s->buf)
        return;
    IDirectSoundBuffer_Stop(s->buf);
    IDirectSoundBuffer_Release(s->buf);
    s->buf = NULL;
}

/* The picture for movie time t: the newest one due, those before it
 * dropped. 1 if one went into the texture. */
static int next_picture(GdlMovie *m, int64_t t, D3DTexture *tex, int *dropped)
{
    int64_t pts;
    D3DLOCKED_RECT lr;

    for (;;) {
        gdl_movie_fill(m, 0, 2);
        if (!gdl_movie_peek_video(m, 0, &pts) || pts > t)
            return 0;
        if (gdl_movie_peek_video(m, 1, &pts) && pts <= t) {
            gdl_movie_take_video(m, NULL, 0);
            (*dropped)++;
            continue;
        }
        if (D3DTexture_LockRect(tex, 0, &lr, NULL, 0) != S_OK) {
            gdl_movie_take_video(m, NULL, 0);
            return 0;
        }
        return gdl_movie_take_video(m, (uint32_t *)lr.pBits, lr.Pitch) == 0;
    }
}

static int setting_set(const char *env)
{
    const char *s = gdl_setting(env);
    return s && *s;
}

void PlayVQMovie(char *strFilename)
{
    const char *name = strFilename ? strFilename : "";
    int net = gdl_net_active();
    const char *session = net ? gdl_net_movies() : NULL;
    char path[300];
    GdlMovie *m = NULL;
    GdlMovieInfo info;
    D3DTexture *tex = NULL;
    D3DSurface *surf = NULL;
    MovieSound snd;
    RECT src, dst;
    int16_t *pcm = NULL;
    int pcm_frames = 0, shown = 0, dropped = 0, skipped = 0, audio_dead = 0, decoded = 0, ended = 0;
    int slow_passes = 0;
    uint64_t t0, last_pass, last_progress, anchor_clock = 0, start_frame;
    int64_t t = 0, anchor_audio = 0, max_drift = 0, limit_us = 0, decode_us = 0, convert_us = 0;
    const char *why = NULL;
    FILE *f;

    memset(&snd, 0, sizeof(snd));
    memset(&info, 0, sizeof(info));
    /* In a session the pads are every console's same merged pads, so this
     * returns on every console or on none. */
    if (skip_held(MOVIE_SKIP_START))
        return;
    snprintf(path, sizeof(path), "d:\\MOVIES\\%s.wmv", name);
    /* In a session the host's movies setting is every console's
     * (net_sim.h): skipped, every console goes on at once. */
    if (session && strcmp(session, "skip") == 0) {
        fprintf(stderr, "gdl: movie %s skipped (the session skips movies: the host's setting)\n", path);
        return;
    }
    if (net && !session && gdl_config.headless && !setting_set("GDL_MOVIES")) {
        fprintf(stderr, "gdl: movie %s skipped (headless; GDL_MOVIES unset)\n", path);
        return;
    }
    if (!movies_on(name, session ? session : gdl_setting("GDL_MOVIES"))) {
        why = "GDL_MOVIES";
    } else {
        /* A test aid: GDL_MOVIE_AS=<name> plays that movie wherever the
         * game plays one, for movies it only reaches deep into a game (a
         * level's, the ending). */
        const char *as = getenv("GDL_MOVIE_AS");
        if (as && *as) {
            fprintf(stderr, "gdl: movie %s played as %s (GDL_MOVIE_AS)\n", path, as);
            snprintf(path, sizeof(path), "d:\\MOVIES\\%s.wmv", as);
        }
        if (!gdl_movie_available()) {
            why = "no decoder in this build";
        } else {
            f = gdl_fopen(path, "rb");
            m = f ? gdl_movie_open(f, path) : NULL;
            if (!m)
                why = "can't open it";
        }
    }
    if (m) {
        gdl_movie_info(m, &info);
        if (D3DDevice_CreateTexture((UINT)info.width, (UINT)info.height, 1, 0, D3DFMT_LIN_X8R8G8B8, 0, &tex) !=
                S_OK ||
            D3DTexture_GetSurfaceLevel(tex, 0, &surf) != S_OK) {
            fprintf(stderr, "gdl: movie %s: no %dx%d texture\n", path, info.width, info.height);
            if (tex)
                D3DResource_Release((D3DResource *)tex);
            tex = NULL;
            surf = NULL;
            gdl_movie_close(m);
            m = NULL;
            why = "no texture";
        }
    }
    if (!m) {
        if (!net) {
            fprintf(stderr, "gdl: movie %s skipped (%s)\n", path, why);
            return;
        }
        /* The others may play it: this console waits for them (or a skip),
         * in step, so every console goes on at the same frame. */
        fprintf(stderr, "gdl: movie %s not played here (%s); waiting for the other players\n", path, why);
    } else {
        src.left = src.top = 0;
        src.right = info.width;
        src.bottom = info.height;
        dst.left = dst.top = 0;
        dst.right = 640;
        dst.bottom = 480;
        /* A movie that never ends on its own (a broken file) still does. */
        limit_us = (info.duration_us > 0 ? info.duration_us : 600000000) + 2000000;

        if (sound_open(&snd, info.sample_rate) == 0) {
            pcm_frames = info.sample_rate / 10;
            pcm = (int16_t *)malloc(sizeof(int16_t) * 2 * (size_t)pcm_frames);
            if (!pcm)
                sound_close(&snd);
        }
        if (snd.buf) {
            sound_feed(&snd, m, pcm, pcm_frames);
            IDirectSoundBuffer_Play(snd.buf, 0, 0, DSBPLAY_LOOPING);
        }
        fprintf(stderr, "gdl: movie %s: %dx%d, %.2f fps, %d Hz, %.1f s\n", path, info.width, info.height, info.fps,
                info.sample_rate, (double)info.duration_us / 1e6);
        D3DDevice_EnableOverlay(TRUE);
    }

    if (net) {
        gdl_net_movie_begin();
        if (!m)
            gdl_net_movie_done();
    }
    ReadControls();
    ControlsUpdate();
    start_frame = gdl_clock_frame();
    t0 = last_pass = last_progress = gdl_clock_us();
    for (;;) {
        uint64_t now = gdl_clock_us();
        int64_t pts;

        /* Away: counted, that time made the sound look stopped, and the
         * clock that then took over was ahead by all of it. */
        slow_passes = now - last_pass > AWAY_US ? slow_passes + 1 : 0;
        if (slow_passes > 0 && slow_passes <= AWAY_PASSES) {
            uint64_t away = now - last_pass - 1000000u / GDL_FRAME_RATE;

            fprintf(stderr, "gdl: movie: %.1f s away skipped\n", (double)away / 1e6);
            t0 += away;
            last_progress += away;
            if (anchor_clock)
                anchor_clock += away;
        }
        last_pass = now;
        if (skip_held(MOVIE_SKIP)) {
            skipped = 1;
            break;
        }
        /* Every console done with it: the same frame everywhere. */
        if (net && gdl_net_movie_all_done())
            break;
        if (m && !ended) {
            /* The clock: the sound played, carried on by the platform
             * clock between the mixer's steps. */
            if (snd.buf && !audio_dead) {
                uint64_t before = snd.played;
                int64_t d;

                sound_update(&snd);
                if (snd.played != before || anchor_clock == 0) {
                    anchor_audio = (int64_t)(snd.played * 1000000u / (uint64_t)snd.rate);
                    anchor_clock = now;
                    if (snd.played != before)
                        last_progress = now;
                }
                if (now - last_progress > AUDIO_STALL_US) {
                    fprintf(stderr, "gdl: movie: the sound stopped moving; timed by the clock\n");
                    audio_dead = 1;
                }
                t = anchor_audio +
                    (int64_t)(now - anchor_clock < AUDIO_CARRY_US ? now - anchor_clock : AUDIO_CARRY_US);
                d = t - (int64_t)(now - t0);
                if (d < 0)
                    d = -d;
                if (d > max_drift)
                    max_drift = d;
            } else {
                t = (int64_t)(now - t0);
            }
            if (next_picture(m, t, tex, &dropped)) {
                D3DDevice_UpdateOverlay(surf, &src, &dst, FALSE, 0);
                shown++;
            }
            sound_feed(&snd, m, pcm, pcm_frames);
            /* Every picture shown: done once the sound has played out. With
             * no sound playing, done at once: nothing takes what sound the
             * decoder still holds, so it never says the movie is over. */
            gdl_movie_fill(m, 0, 1);
            if (t > limit_us ||
                (!gdl_movie_peek_video(m, 0, NULL) &&
                 (!snd.buf || audio_dead || (gdl_movie_fill(m, 0, 1) != 0 && snd.played >= snd.sound_end)))) {
                if (!net)
                    break;
                /* Done here; the last picture stays up until every
                 * console is. */
                ended = 1;
                sound_close(&snd);
                gdl_net_movie_done();
            }
        }
        if (!m)
            D3DDevice_Clear(0, NULL, 0xF3, 0, 1.0f, 0);
        D3DDevice_Swap(0);
        /* With the real clock and no vsync the frame end doesn't wait:
         * sleep to the next picture, at most a 60th of a second. */
        if (!gdl_config.fixed_clock && !gdl_clock_vsync_us()) {
            int64_t wait = 16000;
            if (m && !ended && gdl_movie_peek_video(m, 0, &pts) && pts - t < wait)
                wait = pts - t;
            if (wait >= 1000)
                SDL_Delay((Uint32)(wait / 1000));
        }
        ReadControls();
        ControlsUpdate();
    }
    if (net)
        gdl_net_movie_end();

    if (m) {
        gdl_movie_stats(m, &decoded, &decode_us, &convert_us);
        fprintf(stderr,
                "gdl: movie %s %s at %.2f s after %llu frames: %d pictures shown, %d dropped; decode %.2f ms, "
                "convert %.2f ms a picture; A/V drift at most %.1f ms%s\n",
                path, skipped ? "skipped" : "ended", (double)t / 1e6,
                (unsigned long long)(gdl_clock_frame() - start_frame), shown, dropped,
                decoded ? (double)decode_us / 1000.0 / decoded : 0.0,
                shown ? (double)convert_us / 1000.0 / shown : 0.0, (double)max_drift / 1000.0,
                snd.underruns ? " (the sound fell behind)" : "");
    } else {
        fprintf(stderr, "gdl: movie %s over after %llu frames (%s)\n", path,
                (unsigned long long)(gdl_clock_frame() - start_frame), skipped ? "skipped" : "every player done");
    }
    sound_close(&snd);
    free(pcm);
    D3DDevice_Clear(0, NULL, 0xF3, 0, 1.0f, 0);
    D3DDevice_Swap(0);
    D3DDevice_Clear(0, NULL, 0xF3, 0, 1.0f, 0);
    D3DDevice_BlockUntilVerticalBlank();
    D3DDevice_EnableOverlay(FALSE);
    if (m) {
        D3DResource_Release((D3DResource *)surf);
        D3DResource_Release((D3DResource *)tex);
        gdl_movie_close(m);
    }
}
