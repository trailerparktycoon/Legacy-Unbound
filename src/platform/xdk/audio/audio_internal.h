/* Shared between the DirectSound objects (dsound.c) and the mixer (mix.c).
 * Everything a voice holds that the mixer reads is guarded by
 * gdl_ds_lock()/gdl_ds_unlock(); the SDL audio thread mixes under it. */
#ifndef GDL_AUDIO_INTERNAL_H
#define GDL_AUDIO_INTERNAL_H

#include "xdk/dsound.h"

#define GDL_MIX_RATE 48000
#define GDL_MIX_FRAMES_PER_FRAME (GDL_MIX_RATE / 60) /* 800 under the fixed clock */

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
    uint32_t step;          /* source frames per output frame, Q16 */
    uint32_t loop_begin_f, loop_end_f;

    /* Play state. */
    int playing, looping;
    uint32_t pos;  /* source frame */
    uint32_t frac; /* Q16 */

    /* Two decoded ADPCM blocks (block index, 64 * channels samples). */
    int32_t cache_block[2];
    int16_t cache[2][GDL_XBOX_ADPCM_SAMPLES * 2];
    int cache_next;

    struct IDirectSoundBuffer *prev, *next;
};

void gdl_ds_lock(void);
void gdl_ds_unlock(void);
/* The voice list the mixer walks; add/remove under the lock. */
void gdl_ds_link(IDirectSoundBuffer *b);
void gdl_ds_unlink(IDirectSoundBuffer *b);
/* Recompute the derived fields after a control or format change. */
void gdl_ds_update(IDirectSoundBuffer *b);
/* Output frames mixed since start (for GetTime). */
uint64_t gdl_ds_mixed_frames(void);

#endif
