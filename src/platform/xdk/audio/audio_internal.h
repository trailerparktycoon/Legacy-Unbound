/* Shared between the DirectSound objects (dsound.c) and the mixer (mix.c).
 * Everything a voice holds that the mixer reads is guarded by
 * gdl_ds_lock()/gdl_ds_unlock(); the SDL audio thread mixes under it. */
#ifndef GDL_AUDIO_INTERNAL_H
#define GDL_AUDIO_INTERNAL_H

#include "xdk/dsound.h"

#define GDL_MIX_RATE 48000
#define GDL_MIX_FRAMES_PER_FRAME (GDL_MIX_RATE / 60) /* 800 under the fixed clock */
#define GDL_MIX_TAPS 16 /* resampler kernel length, in source frames */
/* The most a voice's gain moves in one output frame (Q16): a full-scale
 * change takes 240 frames, 5 ms. */
#define GDL_MIX_RAMP 273
/* A sound that starts fades in over this many output frames (1 ms). */
#define GDL_MIX_FADE 48
/* A cut-off sound's tail falls by this much a frame (Q15): about 2 ms to
 * a third, 10 ms to silence. */
#define GDL_MIX_TAIL 32440

struct IDirectSoundBuffer {
    LONG refs;

    /* Sample data: the game's memory after SetBufferData, or `owned`. */
    uint8_t *data;
    DWORD bytes;
    uint8_t *owned;

    /* Format. block is the bytes per sample frame (PCM) or per ADPCM block
     * (36 * channels). frames is the sample frames the data holds. */
    WORD tag;
    WORD channels;
    WORD bits;
    DWORD format_rate;
    DWORD block;
    uint32_t frames;

    /* Controls as the game set them. */
    LONG volume;
    LONG headroom;
    DWORD frequency; /* 0: the format's rate */
    LONG bin_volume[3]; /* front left, right, centre; DSBVOLUME_MIN when absent */
    DWORD loop_start, loop_length; /* bytes; length 0 = to the end */

    /* Derived by gdl_ds_update (under the lock). */
    int32_t gain_l, gain_r; /* Q16 */
    /* The gains the mixer is at: they follow gain_l and gain_r at most
     * GDL_MIX_RAMP a frame, so a volume or pan change doesn't step the
     * waveform. ramp_snap (set when a stopped voice starts) jumps them. */
    int32_t cur_l, cur_r;
    int ramp_snap;
    /* De-clicking (mix.c): the voice's last output (mixer units), a
     * decaying tail left where a sound was cut off mid-waveform, and the
     * frames of fade-in left on a sound that just started. */
    int32_t last_l, last_r;
    int32_t tail_l, tail_r;
    int fade;
    uint32_t step;          /* source frames per output frame, Q16 */
    uint32_t loop_begin_f, loop_end_f;

    /* Play state. */
    int playing, looping;
    /* Rollback (dsound.c): while frames are replayed, whether the buffer
     * plays as those frames see it (rp_valid: else `playing`). */
    int rp_valid, rp_playing;
    uint32_t pos;  /* source frame */
    uint32_t frac; /* Q16 */

    /* Two decoded ADPCM blocks (block index, 64 * channels samples). */
    int32_t cache_block[2];
    int16_t cache[2][GDL_XBOX_ADPCM_SAMPLES * 2];
    int cache_next;

    /* The resampler's window (mix.c): GDL_MIX_TAPS source frames in play
     * order, pos - 7 to pos + 8, each stored twice so the window starting
     * at hist_w is contiguous. la is the next frame to shift in
     * (UINT32_MAX once a one-shot has run out); hist_ok 0 refills from pos. */
    int16_t hist[2][2 * GDL_MIX_TAPS];
    int hist_w, hist_ok;
    uint32_t la;

    struct IDirectSoundBuffer *prev, *next;
};

void gdl_ds_lock(void);
void gdl_ds_unlock(void);
/* The voice list the mixer walks; add/remove under the lock. */
void gdl_ds_link(IDirectSoundBuffer *b);
void gdl_ds_unlink(IDirectSoundBuffer *b);
/* Recompute the derived fields after a control or format change. */
void gdl_ds_update(IDirectSoundBuffer *b);
/* The voice is about to be cut off or jump (Stop, a restart, new data or a
 * new position while it plays): its last output becomes a short tail that
 * fades out, and what plays next fades in. Under the lock. */
void gdl_ds_release(IDirectSoundBuffer *b);
/* The output limiter on (1) or off (0), its gain reset: for tests. Under
 * the lock, or before the mixer runs. */
void gdl_ds_limit(int on);
/* rollback (dsound.c): a one-shot ran out (under the lock). */
void gdl_ds_note_end(IDirectSoundBuffer *b);
/* Output frames mixed since start (for GetTime). */
uint64_t gdl_ds_mixed_frames(void);

#endif
