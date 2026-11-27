/* code\game\sounds.c, second unit: AudioStopAll and PlayWorldSound
 * (0x81B20-0x81B90). PlayWorldSound is a register-argument static; the
 * AudioExplodeWall copy here lies outside the range (cc.py drops it) and
 * only gives it its caller, so cl picks the original's convention.
 * statics.txt exports PlayWorldSound for the asm callers. */
#include "shared/gdl_static.h"
#include "game/sounds.h"
#include "shared/gauntworld.h"

extern int audio_select_state;
void audio_stop_all(void);

/* AudioSFX3 returns its voice (audio.c); sounds.h declares it void. */
typedef unsigned short (*sfx3_fn)(int idx, float *pos, int svol, int pri);

void AudioStopAll(void)
{
    audio_stop_all();
    audio_select_state = 0;
}

GDL_STATIC __declspec(noinline) unsigned short PlayWorldSound(int idx, float *pos)
{
    struct sound_data *s;
    int vol, pri;

    if (idx < 0)
        return 0;
    s = &world_data->sounds[idx];
    if (s->idx < 0)
        return 0;
    vol = s->vol ? s->vol : 224;
    pri = s->pri ? s->pri : 126;
    return ((sfx3_fn)AudioSFX3)(s->idx, pos, vol, pri);
}

void AudioExplodeWall(float *pos, int health)
{
    if (health > 0)
        PlayWorldSound(level_data->audio->hitsnd, pos);
    else
        AudioSFX3(0x2E, pos, 127, 24);
}
