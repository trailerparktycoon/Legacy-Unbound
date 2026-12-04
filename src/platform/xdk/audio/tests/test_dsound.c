/* Headless tests for the DirectSound layer and the mixer, under the fixed
 * clock: each gdl_audio_frame mixes 800 frames and gdl_audio_mix drains
 * them, as the SDL callback would. */
#include "xdk/dsound.h"
#include "gdl_platform.h"
#include "../audio_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int failures;

#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                  \
        }                                                                \
    } while (0)
#define CHECK_EQ(a, b)                                                   \
    do {                                                                 \
        long long a_ = (long long)(a), b_ = (long long)(b);              \
        if (a_ != b_) {                                                  \
            fprintf(stderr, "%s:%d: %s == %lld, expected %lld\n", __FILE__, __LINE__, #a, a_, b_); \
            failures++;                                                  \
        }                                                                \
    } while (0)

static int16_t out[800 * 2];
/* The frame's last stereo pair: settled after a volume ramp (5 ms) or a
 * start's fade-in (1 ms). */
#define LAST_L (800 * 2 - 2)
#define LAST_R (800 * 2 - 1)

/* One game frame: mix and drain it. */
static void frame(void)
{
    gdl_audio_frame();
    gdl_audio_mix(out, (int)sizeof(out));
}

static void frames(int n)
{
    while (n--)
        frame();
}

static WAVEFORMATEX pcm16(WORD channels, DWORD rate)
{
    WAVEFORMATEX f;

    memset(&f, 0, sizeof(f));
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = channels;
    f.nSamplesPerSec = rate;
    f.wBitsPerSample = 16;
    f.nBlockAlign = (WORD)(2 * channels);
    f.nAvgBytesPerSec = rate * f.nBlockAlign;
    return f;
}

/* The ADPCM format as the game fills it (adsAssignVoices). */
static XBOXADPCMWAVEFORMAT adpcm(WORD channels, DWORD rate)
{
    XBOXADPCMWAVEFORMAT f;

    memset(&f, 0, sizeof(f));
    f.wfx.wFormatTag = WAVE_FORMAT_XBOX_ADPCM;
    f.wfx.nChannels = channels;
    f.wfx.nSamplesPerSec = rate;
    f.wfx.nAvgBytesPerSec = rate * 36 * channels / 64;
    f.wfx.nBlockAlign = (WORD)(36 * channels);
    f.wfx.wBitsPerSample = 4;
    f.wfx.cbSize = 2;
    f.wSamplesPerBlock = 64;
    return f;
}

static LPDIRECTSOUNDBUFFER make(WAVEFORMATEX *f, DWORD bytes)
{
    DSBUFFERDESC d;
    LPDIRECTSOUNDBUFFER b = NULL;

    memset(&d, 0, sizeof(d));
    d.dwSize = sizeof(d);
    d.dwFlags = DSBCAPS_CTRLFREQUENCY | DSBCAPS_CTRLVOLUME;
    d.dwBufferBytes = bytes;
    d.lpwfxFormat = f;
    CHECK_EQ(DirectSoundCreateBuffer(&d, &b), S_OK);
    /* The checks below are at full scale; test_headroom has the default. */
    IDirectSoundBuffer_SetHeadroom(b, 0);
    return b;
}

static DWORD cursor(LPDIRECTSOUNDBUFFER b)
{
    DWORD play = 0xFFFFFFFF, write = 0;

    CHECK_EQ(IDirectSoundBuffer_GetCurrentPosition(b, &play, &write), S_OK);
    return play;
}

static DWORD status(LPDIRECTSOUNDBUFFER b)
{
    DWORD s = 0xFFFFFFFF;

    CHECK_EQ(IDirectSoundBuffer_GetStatus(b, &s), S_OK);
    return s;
}

/* A hand-built block: header -200, step index 10, then codes 0x0B 0x30 ...
 * (byte i = i*37+11, the unused last nibble 0). The expected samples were
 * worked out from the IMA step and index tables; they include clamps at
 * both ends. */
static void test_adpcm_known_answer(void)
{
    static const int16_t expect[64] = {
        -200,   -215,   -213,   -211,   -200,  -183,   -158,   -175,  -129,  -230,  -273,   -153,   -299,
        -357,   -588,   -998,   -942,   -585,  -262,   -304,   117,   -500,  733,   1614,   813,    2998,
        187,    -3215,  -9162,  -6731,  -4522, 4184,   12489,  4939,  15725, 17160, 15855,  28907,  20221,
        12325,  -597,   -26656, -32768, 4094,  16380,  5208,   28907, -11104, 32767, 32767, 29043, 25658,
        10270,  -20509, -32768, -12290, -32768, 28668, 32767, -751,  27918, 32767, 32767, 32767};
    uint8_t mono[36], stereo[72];
    int16_t got[128], other[64];
    int i;

    mono[0] = 0x38; /* -200 */
    mono[1] = 0xFF;
    mono[2] = 10;
    mono[3] = 0;
    for (i = 0; i < 32; i++)
        mono[4 + i] = (uint8_t)(i * 37 + 11);
    mono[35] &= 0x0F;
    gdl_xbox_adpcm_decode(mono, 1, got);
    for (i = 0; i < 64; i++)
        CHECK_EQ(got[i], expect[i]);

    /* Stereo: headers first, then 4 bytes of codes per channel in turn.
     * The right channel is a different block; each must decode as if mono. */
    {
        uint8_t right[36];
        for (i = 0; i < 36; i++)
            right[i] = (uint8_t)(i * 91 + 5);
        right[2] = 30;
        right[3] = 0;
        memcpy(stereo, mono, 4);
        memcpy(stereo + 4, right, 4);
        for (i = 0; i < 8; i++) {
            memcpy(stereo + 8 + i * 8, mono + 4 + i * 4, 4);
            memcpy(stereo + 12 + i * 8, right + 4 + i * 4, 4);
        }
        gdl_xbox_adpcm_decode(right, 1, other);
        gdl_xbox_adpcm_decode(stereo, 2, got);
        for (i = 0; i < 64; i++) {
            CHECK_EQ(got[2 * i], expect[i]);
            CHECK_EQ(got[2 * i + 1], other[i]);
        }
    }
}

static void fill16(LPDIRECTSOUNDBUFFER b, DWORD bytes, int16_t v)
{
    LPVOID p1, p2;
    DWORD n1, n2, i;

    CHECK_EQ(IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER), S_OK);
    CHECK_EQ(n1, bytes);
    CHECK_EQ(n2, 0);
    for (i = 0; i < n1 / 2; i++)
        ((int16_t *)p1)[i] = v;
    IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
}

static void test_pcm_loop_and_cursors(void)
{
    WAVEFORMATEX f = pcm16(1, 48000);
    LPDIRECTSOUNDBUFFER b = make(&f, 2000); /* 1000 frames */
    DWORD play, write;

    fill16(b, 2000, 1000);
    CHECK_EQ(status(b), 0);
    CHECK_EQ(cursor(b), 0);
    frame(); /* not playing: nothing moves */
    CHECK_EQ(cursor(b), 0);

    CHECK_EQ(IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING), S_OK);
    CHECK_EQ(status(b), DSBSTATUS_PLAYING | DSBSTATUS_LOOPING);
    frame();
    CHECK_EQ(cursor(b), 1600); /* 800 frames * 2 bytes */
    IDirectSoundBuffer_GetCurrentPosition(b, &play, &write);
    CHECK_EQ(write, 1602);
    frame();
    CHECK_EQ(cursor(b), 1200); /* 1600 frames wraps to 600 */
    frames(3);
    CHECK_EQ(cursor(b), (4000 % 1000) * 2);
    CHECK_EQ(status(b), DSBSTATUS_PLAYING | DSBSTATUS_LOOPING);

    /* Loop region [200, 700) frames. From the start: 0..700, then 200.. */
    CHECK_EQ(IDirectSoundBuffer_SetLoopRegion(b, 400, 1000), S_OK);
    CHECK_EQ(IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_FROMSTART | DSBPLAY_LOOPING), S_OK);
    CHECK_EQ(cursor(b), 0);
    frame();
    CHECK_EQ(cursor(b), 300 * 2);
    frame();
    CHECK_EQ(cursor(b), 600 * 2); /* 300 + 800 = 1100 -> 200 + 400 */

    /* Stop holds the position; Play without FROMSTART resumes there. */
    CHECK_EQ(IDirectSoundBuffer_Stop(b), S_OK);
    CHECK_EQ(status(b), 0);
    frame();
    CHECK_EQ(cursor(b), 1200);
    IDirectSoundBuffer_Play(b, 0, 0, 0); /* one shot from 600 */
    CHECK_EQ(status(b), DSBSTATUS_PLAYING);
    frame(); /* reaches the end at 1000: stops and rewinds */
    CHECK_EQ(status(b), 0);
    CHECK_EQ(cursor(b), 0);

    /* SetCurrentPosition. */
    CHECK_EQ(IDirectSoundBuffer_SetCurrentPosition(b, 100), S_OK);
    CHECK_EQ(cursor(b), 100);

    CHECK_EQ(IDirectSoundBuffer_Release(b), 0);
}

static void test_frequency_and_pitch(void)
{
    WAVEFORMATEX f = pcm16(1, 48000);
    LPDIRECTSOUNDBUFFER b = make(&f, 200000); /* 100000 frames */

    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    IDirectSoundBuffer_SetFrequency(b, 24000);
    frame();
    CHECK_EQ(cursor(b), 400 * 2);
    IDirectSoundBuffer_SetFrequency(b, 12000);
    frame();
    CHECK_EQ(cursor(b), 600 * 2);
    IDirectSoundBuffer_SetPitch(b, 4096); /* one octave up from 48 kHz */
    frame();
    CHECK_EQ(cursor(b), 2200 * 2);
    IDirectSoundBuffer_SetPitch(b, 0);
    frame();
    CHECK_EQ(cursor(b), 3000 * 2);
    IDirectSoundBuffer_SetFrequency(b, DSBFREQUENCY_ORIGINAL);
    frame();
    CHECK_EQ(cursor(b), 3800 * 2);
    IDirectSoundBuffer_Release(b);

    /* A 12 kHz voice, as the game's PCM voices are: 200 frames per frame. */
    f = pcm16(1, 12000);
    b = make(&f, 2000);
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    frame();
    CHECK_EQ(cursor(b), 400);
    IDirectSoundBuffer_Release(b);
}

static void test_volume(void)
{
    WAVEFORMATEX f = pcm16(1, 48000);
    LPDIRECTSOUNDBUFFER b = make(&f, 4000);
    DSMIXBINVOLUMEPAIR pairs[1] = {{DSMIXBIN_FRONT_LEFT, 0}};
    DSMIXBINS bins = {1, pairs};

    fill16(b, 4000, 16000);
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    frame();
    CHECK_EQ(out[LAST_L], 16000);
    CHECK_EQ(out[LAST_R], 16000);
    CHECK_EQ(out[1598], 16000);

    IDirectSoundBuffer_SetVolume(b, -600); /* -6 dB: 16000 * 10^-0.3 = 8019 */
    frame();
    CHECK(out[LAST_L] >= 8017 && out[LAST_L] <= 8021);
    CHECK_EQ(out[LAST_L], out[LAST_R]);

    IDirectSoundBuffer_SetVolume(b, DSBVOLUME_MIN);
    frame();
    CHECK_EQ(out[LAST_L], 0);
    CHECK_EQ(out[LAST_R], 0);

    /* Only the front-left bin: the right channel is silent. */
    IDirectSoundBuffer_SetVolume(b, 0);
    IDirectSoundBuffer_SetMixBins(b, &bins);
    frame();
    CHECK_EQ(out[LAST_L], 16000);
    CHECK_EQ(out[LAST_R], 0);
    pairs[0].lVolume = -2000; /* -20 dB on the bin */
    IDirectSoundBuffer_SetMixBinVolumes(b, &bins);
    frame();
    CHECK(out[LAST_L] >= 1599 && out[LAST_L] <= 1601);

    /* Two voices sum past full scale: the limiter holds them at its
     * ceiling (30000) instead of clipping, and lets go once they stop. */
    {
        LPDIRECTSOUNDBUFFER c = make(&f, 4000);
        int i, over = 0;
        fill16(c, 4000, 30000);
        IDirectSoundBuffer_SetMixBins(b, NULL);
        gdl_ds_limit(1);
        IDirectSoundBuffer_Play(c, 0, 0, DSBPLAY_LOOPING);
        frame();
        for (i = 0; i < 800 * 2; i++)
            over += out[i] > 30000;
        CHECK_EQ(over, 0);
        CHECK_EQ(out[LAST_L], 30000);
        IDirectSoundBuffer_Release(c);
    }
    frames(60); /* the limiter's gain recovers */
    CHECK_EQ(out[LAST_L], 16000);
    gdl_ds_limit(0); /* the other tests check exact levels */
    IDirectSoundBuffer_Release(b);
}

/* A plain buffer starts 6 dB down, as on the Xbox; a 3D one doesn't. */
static void test_headroom(void)
{
    WAVEFORMATEX f = pcm16(1, 48000);
    DSBUFFERDESC d;
    LPDIRECTSOUNDBUFFER b = NULL, c = NULL;

    memset(&d, 0, sizeof(d));
    d.dwSize = sizeof(d);
    d.dwFlags = DSBCAPS_CTRLFREQUENCY | DSBCAPS_CTRLVOLUME;
    d.dwBufferBytes = 4000;
    d.lpwfxFormat = &f;
    CHECK_EQ(DirectSoundCreateBuffer(&d, &b), S_OK);
    fill16(b, 4000, 16000);
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    frame();
    CHECK(out[LAST_L] >= 8017 && out[LAST_L] <= 8021); /* 16000 * 10^-0.3 */
    CHECK_EQ(out[LAST_L], out[LAST_R]);

    IDirectSoundBuffer_SetVolume(b, -600); /* adds to the headroom: -12 dB */
    frame();
    CHECK(out[LAST_L] >= 4017 && out[LAST_L] <= 4021);
    IDirectSoundBuffer_SetHeadroom(b, 0);
    frame();
    CHECK(out[LAST_L] >= 8017 && out[LAST_L] <= 8021);
    IDirectSoundBuffer_Release(b);

    d.dwFlags |= DSBCAPS_CTRL3D;
    CHECK_EQ(DirectSoundCreateBuffer(&d, &c), S_OK);
    fill16(c, 4000, 16000);
    IDirectSoundBuffer_Play(c, 0, 0, DSBPLAY_LOOPING);
    frame();
    CHECK_EQ(out[LAST_L], 16000);
    IDirectSoundBuffer_Release(c);
}

static void test_refcount_and_device(void)
{
    LPDIRECTSOUND ds = NULL, ds2 = NULL;
    LPDIRECTSOUNDBUFFER b = NULL;
    DSBUFFERDESC d;
    DSCAPS caps;
    DWORD spk = 0;
    REFERENCE_TIME t0 = 0, t1 = 0;
    WAVEFORMATEX f = pcm16(1, 12000);
    DSMIXBINVOLUMEPAIR pairs[2] = {{DSMIXBIN_FRONT_LEFT, 0}, {DSMIXBIN_FRONT_RIGHT, 0}};
    DSMIXBINS bins = {2, pairs};

    CHECK_EQ(DirectSoundCreate(NULL, &ds, NULL), S_OK);
    CHECK(ds != NULL);
    CHECK_EQ(IDirectSound_AddRef(ds), 2);
    CHECK_EQ(DirectSoundCreate(NULL, &ds2, NULL), S_OK);
    CHECK(ds2 == ds);
    CHECK_EQ(IDirectSound_Release(ds2), 2);
    CHECK_EQ(IDirectSound_GetCaps(ds, &caps), S_OK);
    CHECK_EQ(IDirectSound_GetSpeakerConfig(ds, &spk), S_OK);
    CHECK_EQ(spk, DSSPEAKER_STEREO);

    /* As _aud_init does: no bytes yet, mix bins FL/FR at 0, then AddRef. */
    memset(&d, 0, sizeof(d));
    d.dwSize = sizeof(d);
    d.dwFlags = 0xA0;
    d.lpwfxFormat = &f;
    d.lpMixBins = &bins;
    CHECK_EQ(IDirectSound_CreateSoundBuffer(ds, &d, &b, NULL), S_OK);
    CHECK_EQ(IDirectSoundBuffer_AddRef(b), 2);
    CHECK_EQ(IDirectSoundBuffer_Release(b), 1);
    CHECK_EQ(IDirectSoundBuffer_Release(b), 0);

    IDirectSound_GetTime(ds, &t0);
    frames(6);
    IDirectSound_GetTime(ds, &t1);
    CHECK_EQ(t1 - t0, 1000000); /* 6 frames = 0.1 s in 100 ns units */

    CHECK_EQ(IDirectSound_Release(ds), 1);
    CHECK_EQ(IDirectSound_Release(ds), 0);
}

static void test_status_and_buffer_data(void)
{
    XBOXADPCMWAVEFORMAT fa = adpcm(1, 48000);
    WAVEFORMATEX fp = pcm16(1, 12000);
    LPDIRECTSOUNDBUFFER b = make(&fp, 0);
    static uint8_t blocks[36 * 4];
    int i;

    /* No data: Play is accepted but there is nothing to mix. */
    CHECK_EQ(status(b), 0);
    for (i = 0; i < 4; i++) {
        blocks[i * 36 + 2] = 20;
        memset(blocks + i * 36 + 4, 0x31, 32);
    }
    /* As adsAssignVoices does: SetFormat, SetFrequency, SetBufferData, Play. */
    CHECK_EQ(IDirectSoundBuffer_SetFormat(b, &fa.wfx), S_OK);
    CHECK_EQ(IDirectSoundBuffer_SetFrequency(b, 48000), S_OK);
    CHECK_EQ(IDirectSoundBuffer_SetBufferData(b, blocks, sizeof(blocks)), S_OK);
    CHECK_EQ(IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_FROMSTART | DSBPLAY_LOOPING), S_OK);
    CHECK_EQ(status(b), DSBSTATUS_PLAYING | DSBSTATUS_LOOPING);
    frame(); /* 800 frames of a 256-frame loop: frame 32, in block 0 */
    CHECK_EQ(cursor(b), 0);
    CHECK_EQ(status(b), DSBSTATUS_PLAYING | DSBSTATUS_LOOPING);
    IDirectSoundBuffer_SetFrequency(b, 12000); /* 200 per frame: 232 */
    frame();
    CHECK_EQ(cursor(b), 3 * 36);

    /* One shot: plays the 256 frames out, then stops and rewinds. */
    IDirectSoundBuffer_SetFrequency(b, 48000);
    CHECK_EQ(IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_FROMSTART), S_OK);
    CHECK_EQ(status(b), DSBSTATUS_PLAYING);
    frame();
    CHECK_EQ(status(b), 0);
    CHECK_EQ(cursor(b), 0);

    /* Detaching the data stops it. */
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    CHECK_EQ(IDirectSoundBuffer_SetBufferData(b, NULL, 0), S_OK);
    CHECK_EQ(status(b), 0);
    CHECK_EQ(IDirectSoundBuffer_SetBufferData(b, NULL, 8), E_INVALIDARG);
    IDirectSoundBuffer_Release(b);
}

/* Power of `hz` in the left channel of `out` (Goertzel), relative to a
 * full-scale sine, in dB. */
static double tone_db(double hz)
{
    const double pi = 3.14159265358979323846;
    double w = 2.0 * pi * hz / 48000.0, c = 2.0 * cos(w), s1 = 0, s2 = 0, p;
    int i, n = 600; /* 4, 8 and 16 kHz fall on whole bins */

    for (i = 0; i < n; i++) {
        double s = out[2 * i] / 32768.0 + c * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    p = s1 * s1 + s2 * s2 - c * s1 * s2;
    return 10.0 * log10(p / ((double)n * n / 4.0) + 1e-30);
}

/* A 4 kHz tone in a 12 kHz voice, as the game's PCM voices are: the
 * resampler keeps it and its images at 8 and 16 kHz are far below it
 * (linear interpolation left them 14 and 30 dB down). */
static void test_resample_images(void)
{
    WAVEFORMATEX f = pcm16(1, 12000);
    LPDIRECTSOUNDBUFFER b = make(&f, 2400); /* 1200 frames, 400 periods */
    LPVOID p1, p2;
    DWORD n1, n2, i;
    static const int16_t period[3] = {0, 13856, -13856}; /* 16000 sin */
    double sig, img1, img2;

    IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER);
    for (i = 0; i < n1 / 2; i++)
        ((int16_t *)p1)[i] = period[i % 3];
    IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    frames(2);
    sig = tone_db(4000);
    img1 = tone_db(8000);
    img2 = tone_db(16000);
    CHECK(sig > -7.0 && sig < -5.0); /* 16000 / 32768: -6.2 dB */
    CHECK(img1 < sig - 60.0);
    CHECK(img2 < sig - 60.0);
    if (img1 >= sig - 60.0 || img2 >= sig - 60.0)
        fprintf(stderr, "tone %.1f dB, images %.1f and %.1f dB\n", sig, img1, img2);
    IDirectSoundBuffer_Release(b);
}

/* FNV-1a over a mixed scenario: ADPCM and PCM voices, rate and volume
 * changes, a loop region. */
static uint64_t scenario(void)
{
    static uint8_t blocks[36 * 16];
    XBOXADPCMWAVEFORMAT fa = adpcm(1, 48000);
    WAVEFORMATEX fp = pcm16(2, 22050);
    LPDIRECTSOUNDBUFFER a = make(&fa.wfx, 0), p = make(&fp, 8000);
    uint64_t h = 1469598103934665603ull;
    LPVOID p1, p2;
    DWORD n1, n2, i;
    int fr;

    for (i = 0; i < sizeof(blocks); i++)
        blocks[i] = (uint8_t)(i * 131 + 7);
    for (i = 0; i < 16; i++)
        blocks[i * 36 + 2] = (uint8_t)(i * 5), blocks[i * 36 + 3] = 0;
    IDirectSoundBuffer_SetBufferData(a, blocks, sizeof(blocks));
    IDirectSoundBuffer_Lock(p, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER);
    for (i = 0; i < n1 / 2; i++)
        ((int16_t *)p1)[i] = (int16_t)((i * 2654435761u) >> 16);
    IDirectSoundBuffer_Unlock(p, p1, n1, p2, n2);
    IDirectSoundBuffer_SetLoopRegion(p, 400, 4000);
    IDirectSoundBuffer_Play(a, 0, 0, DSBPLAY_FROMSTART | DSBPLAY_LOOPING);
    IDirectSoundBuffer_Play(p, 0, 0, DSBPLAY_FROMSTART | DSBPLAY_LOOPING);
    for (fr = 0; fr < 40; fr++) {
        if (fr == 10)
            IDirectSoundBuffer_SetPitch(a, -1500);
        if (fr == 20)
            IDirectSoundBuffer_SetVolume(p, -350);
        if (fr == 30)
            IDirectSoundBuffer_SetFrequency(p, 44100);
        frame();
        for (i = 0; i < sizeof(out); i++) {
            h ^= ((const uint8_t *)out)[i];
            h *= 1099511628211ull;
        }
        h ^= cursor(a) * 31u + cursor(p);
    }
    IDirectSoundBuffer_Release(a);
    IDirectSoundBuffer_Release(p);
    return h;
}

static void test_deterministic(void)
{
    uint64_t h1 = scenario(), h2 = scenario();

    CHECK(h1 == h2);
    CHECK(h1 != 1469598103934665603ull);
}

/* The ring under the fixed clock: an undrained frame is kept, a drain
 * past it plays silence. */
static void test_ring(void)
{
    WAVEFORMATEX f = pcm16(1, 48000);
    LPDIRECTSOUNDBUFFER b = make(&f, 4000);
    int16_t two[1600 * 2];

    fill16(b, 4000, 1234);
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    gdl_audio_frame();
    gdl_audio_mix(two, (int)sizeof(two));
    CHECK_EQ(two[0], 0); /* the start fades in */
    CHECK_EQ(two[1599], 1234);
    CHECK_EQ(two[1600], 0);
    CHECK_EQ(two[3199], 0);
    IDirectSoundBuffer_Release(b);
}

/* No steps: a volume change ramps, a start fades in, a cut leaves a tail. */
static int max_step(int ch)
{
    int i, m = 0;

    for (i = 2 + ch; i < 800 * 2; i += 2) {
        int d = out[i] - out[i - 2];
        if (d < 0)
            d = -d;
        if (d > m)
            m = d;
    }
    return m;
}

static void test_declick(void)
{
    WAVEFORMATEX f = pcm16(1, 48000);
    LPDIRECTSOUNDBUFFER b = make(&f, 4000);
    int last;

    fill16(b, 4000, 16000);
    IDirectSoundBuffer_SetHeadroom(b, 0);
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    frame();
    CHECK(out[0] < 1000);          /* fades in */
    CHECK(max_step(0) <= 400);
    CHECK_EQ(out[LAST_L], 16000);
    IDirectSoundBuffer_SetVolume(b, DSBVOLUME_MIN);
    frame();
    CHECK(out[0] > 15000);         /* ramps down from where it was */
    CHECK(max_step(0) <= 100);
    CHECK_EQ(out[LAST_L], 0);
    IDirectSoundBuffer_SetVolume(b, 0);
    frame();
    last = out[LAST_L];
    CHECK_EQ(last, 16000);
    IDirectSoundBuffer_Stop(b);    /* cut mid-sound: a tail, not a step */
    frame();
    CHECK(out[0] > 15000);
    CHECK(max_step(0) <= 400);
    CHECK(out[LAST_L] < 100);
    frame();
    CHECK_EQ(out[LAST_L], 0);
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    frame();
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING | DSBPLAY_FROMSTART); /* restart while playing */
    frame();
    CHECK(max_step(0) <= 400);
    frame(); /* the old sound's tail is gone */
    CHECK_EQ(out[LAST_L], 16000);
    IDirectSoundBuffer_Release(b);
}

/* Rollback (dsound.c's journal): frames replayed after a go-back. */
void gdl_ds_frame_begin(uint64_t frame);
void gdl_ds_replay_begin(uint64_t from, uint64_t live);
void gdl_ds_replay_end(void);

static void test_rollback_replays(void)
{
    static int16_t pcm[48000];
    WAVEFORMATEX f = pcm16(1, 48000);
    LPDIRECTSOUNDBUFFER a = make(&f, 0), b = make(&f, 0), c = make(&f, 0);
    DWORD pos;

    for (int i = 0; i < 48000; i++)
        pcm[i] = (int16_t)((i % 100) * 300 - 15000);
    IDirectSoundBuffer_SetBufferData(a, pcm, sizeof(pcm));
    IDirectSoundBuffer_SetBufferData(b, pcm, sizeof(pcm));
    IDirectSoundBuffer_SetBufferData(c, pcm, sizeof(pcm));

    /* Frame 10's first run starts a; frames 11 and 12 go by. */
    gdl_ds_frame_begin(10);
    IDirectSoundBuffer_Play(a, 0, 0, 0);
    frame();
    gdl_ds_frame_begin(11);
    frame();
    gdl_ds_frame_begin(12);
    frame();
    pos = cursor(a);
    CHECK(pos > 0);

    /* Back to frame 9's end: the replay of frame 10 starts a again. It
     * plays on where it was, and the frame sees a stopped until then. */
    gdl_ds_replay_begin(10, 12);
    gdl_ds_frame_begin(10);
    CHECK_EQ(status(a), 0); /* as frame 10 saw it before its start */
    IDirectSoundBuffer_Play(a, 0, 0, 0);
    CHECK_EQ(cursor(a), pos); /* not from the start again */
    CHECK_EQ(status(a), DSBSTATUS_PLAYING);
    gdl_ds_frame_begin(11);
    gdl_ds_frame_begin(12);
    gdl_ds_replay_end();
    gdl_ds_frame_begin(13);
    CHECK_EQ(status(a), DSBSTATUS_PLAYING);
    CHECK_EQ(cursor(a), pos);

    /* Again, but the replay picks voice b for the same sound: a's sound
     * moves to b where it is, and a falls silent. */
    gdl_ds_replay_begin(10, 13);
    gdl_ds_frame_begin(10);
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    CHECK_EQ(cursor(b), pos);
    gdl_ds_replay_end();
    gdl_ds_frame_begin(14);
    CHECK_EQ(status(a), 0);
    CHECK_EQ(status(b), DSBSTATUS_PLAYING);

    /* A replay that doesn't start it at all: stopped at the replays' end. */
    gdl_ds_replay_begin(10, 14);
    gdl_ds_frame_begin(10);
    gdl_ds_frame_begin(11);
    gdl_ds_replay_end();
    gdl_ds_frame_begin(15);
    CHECK_EQ(status(b), 0);

    /* A start the first run never made: it starts, on by the frames since
     * (5 frames at 34 ms of 48 kHz). */
    gdl_ds_replay_begin(10, 15);
    gdl_ds_frame_begin(10);
    IDirectSoundBuffer_Play(c, 0, 0, DSBPLAY_FROMSTART);
    CHECK_EQ(cursor(c), 5 * 48000 * 34 / 1000 * 2);
    gdl_ds_replay_end();
    gdl_ds_frame_begin(16);
    CHECK_EQ(status(c), DSBSTATUS_PLAYING);

    IDirectSoundBuffer_Stop(c);
    IDirectSoundBuffer_Release(a);
    IDirectSoundBuffer_Release(b);
    IDirectSoundBuffer_Release(c);
}

int main(void)
{
    gdl_config.fixed_clock = 1;
    gdl_config.headless = 1;
    gdl_ds_limit(0);

    test_adpcm_known_answer();
    test_pcm_loop_and_cursors();
    test_frequency_and_pitch();
    test_volume();
    test_headroom();
    test_refcount_and_device();
    test_status_and_buffer_data();
    test_resample_images();
    test_deterministic();
    test_ring();
    test_declick();
    test_rollback_replays();

    if (failures) {
        fprintf(stderr, "test_dsound: %d failures\n", failures);
        return 1;
    }
    printf("test_dsound: ok\n");
    return 0;
}
