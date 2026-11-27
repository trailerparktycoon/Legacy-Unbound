/* code\game\sounds.c, second unit: AudioTimeBomb to AudioLeafFall
 * (0x84630-0x847B0). It is a separate unit because AudioRotator and
 * AudioElevator, between it and src/code/game/sounds.c, don't match yet
 * (docs/matching.md, Parked); merge the two when they do. */
#include "game/audio.h"

void AudioSFX3(int idx, float *pos, int svol, int pri);

/* Not named yet: see sounds.c. */
extern int lbl_00BD4C00;            /* current world, 0..13 */
extern int lbl_00BD4BC0;            /* level within the world? */
extern int lbl_001289A0[14];        /* wood barrel sound by world */
extern int lbl_001289D8[14];        /* poison barrel */
extern int lbl_00128A10[14];        /* barrel explode */
extern int lbl_00128A48[14];        /* rock fall */
extern int lbl_00128A80[14];        /* leaf fall */

void AudioTimeBomb(void)
{
    AudioFX(45, 224, 20);
}

void AudioSuicideBomb(float *pos)
{
    AudioSFX3(56, pos, 224, 50);
}

void AudioWoodBarrel(float *pos)
{
    int snd = lbl_001289A0[lbl_00BD4C00];

    if (snd >= 0)
        AudioSFX3(snd, pos, 224, 85);
}

void AudioPoisonBarrel(float *pos)
{
    int snd = lbl_001289D8[lbl_00BD4C00];

    if (snd >= 0)
        AudioSFX3(snd, pos, 224, 85);
}

void AudioBarrelExplode(float *pos)
{
    int snd = lbl_00128A10[lbl_00BD4C00];

    if (snd >= 0)
        AudioSFX3(snd, pos, 224, 85);
}

void AudioTentacle(float *pos)
{
    AudioSFX3(0x250001, pos, 224, 50);
}

void AudioRockFall(float *pos)
{
    int snd = lbl_00128A48[lbl_00BD4C00];

    if (lbl_00BD4C00 == 6) {
        if (lbl_00BD4BC0 == 1)
            snd = 0x390000;
    } else if (lbl_00BD4C00 == 9 && lbl_00BD4BC0 == 4)
        snd = 0x32000D;
    if (snd >= 0)
        AudioSFX3(snd, pos, 224, 18);
}

void AudioLeafFall(float *pos)
{
    int snd = lbl_00128A80[lbl_00BD4C00];

    if (snd >= 0)
        AudioSFX3(snd, pos, 224, 18);
}
