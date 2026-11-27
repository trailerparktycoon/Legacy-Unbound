/* code\game\sounds.c, seventh unit: AudioEffect (0x844B0-0x84630); see
 * sounds_3.c. PlayWorldSound (0x81B30) is a register-argument static whose
 * callers are AudioEffect and AudioExplodeWall; the copy here is dropped
 * (symbols_manual.txt names it) and only gives AudioEffect its convention. */
#include "game/sounds.h"
#include "shared/gauntworld.h"

extern int lbl_001287F0[][5];       /* snd_potion (PDB file static) */

static void PlayWorldSound(int idx, float *pos)
{
    struct sound_data *s;
    int vol, pri;

    if (idx < 0)
        return;
    s = &world_data->sounds[idx];
    if (s->idx < 0)
        return;
    vol = s->vol;
    if (vol == 0)
        vol = 224;
    pri = s->pri;
    if (pri == 0)
        pri = 126;
    AudioSFX3(s->idx, pos, vol, pri);
}

void AudioEffect(int a, float *pos)
{
    int snd = a;
    int vol = 224;
    int pri = 126;

    switch (a) {
    case 1:
        snd = 0x30000B;
        pri = 14;
        break;
    case 2:
        snd = 0x39;
        pri = 54;
        break;
    case 3:
        snd = 0x30000D;
        pri = 14;
        break;
    case 5:
        PlayWorldSound(level_data->audio->hitsnd, pos);
        return;
    case 6:
        snd = 0x3F;
        vol = 127;
        pri = 40;
        break;
    case 7:
        snd = 0x40;
        vol = 127;
        pri = 40;
        break;
    case 4:
        snd = 0x38;
        pri = 50;
        break;
    case 8:
        snd = lbl_001287F0[0][1];
        vol = 127;
        pri = 15;
        break;
    case 9:
        snd = lbl_001287F0[0][2];
        vol = 127;
        pri = 15;
        break;
    case 10:
        snd = lbl_001287F0[0][3];
        vol = 127;
        pri = 15;
        break;
    case 11:
        snd = lbl_001287F0[0][4];
        vol = 127;
        pri = 15;
        break;
    case 12:
        snd = 0x310011;
        vol = 127;
        pri = 14;
        break;
    }
    if (snd >= 0)
        AudioSFX3(snd, pos, vol, pri);
}
