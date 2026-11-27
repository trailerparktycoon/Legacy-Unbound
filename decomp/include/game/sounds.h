/* code\game\sounds.c: what its units share (lane game-pz). */
#ifndef GAME_SOUNDS_H
#define GAME_SOUNDS_H

#include "game/audio.h"
#include "shared/gauntworld.h"

/* code\game\audio.c */
float AudioAnyQueAdd4(int que, int idx, int vol, int pan, int pri, float len, float maxdt);
float AudioQueAdd4(int idx, int vol, int pan, int pri, float len, float maxdt);
void AudioSFX(int idx, float *pos, int svol, int pri);
void AudioSFX2(int idx, int pan, int svol, int pri);
void AudioSFX3(int idx, float *pos, int svol, int pri);
unsigned short AudioLOOP(int idx, float *pos, int svol, int pri);
int AudioSoundExists(int idx);
void AudioSoundKill(int idx);
int AudioPriExists(int pri);
int AudioAng(float *pos);
void AudioTrackPan(int trackmask, int pan);
void AudioTrackKill(int trackmask);
float AudioSoundLength(int snd);

int RandInt(int n);

/* sounds.c */
void AudioPlayerEatFood(int player, int type);

/* Not named yet: data the asm units define (lbl_XXXXXXXX). The .bss here
 * is reordered against the PDB; a +0x70360 delta fits the first three. */
extern int lbl_00BD4BB0;            /* PrevGameWorld? */
extern int lbl_00BD4BC0;            /* CurLevel? */
extern int lbl_00BD4C00;            /* CurWorld? current world, 0..13 */
extern int lbl_00BED368;            /* speech queue length: speech is queued while <= 2 */

/* Queue a line of speech unless the speech queue is full. */
#define SPEECH(snd, maxdt) \
    if (lbl_00BED368 <= 2) \
        AudioAnyQueAdd4(1, (snd), 224, 127, 2, -1.0f, (maxdt))

#endif
