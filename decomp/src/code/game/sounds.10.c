/* code\game\sounds.c, tenth unit: AudioExplodeWall (0x85200-0x85240). Calls
 * the register-argument static PlayWorldSound; the copy here is dropped
 * (symbols_manual.txt names it) and only gives the call its convention. */
#include "game/sounds.h"
#include "shared/gauntworld.h"

static __declspec(noinline) void PlayWorldSound(int idx, float *pos)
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

void AudioExplodeWall(float *pos, int health)
{
    if (health > 0)
        PlayWorldSound(level_data->audio->hitsnd, pos);
    else
        AudioSFX3(0x2E, pos, 127, 24);
}
