/* code\game\sounds.c, fifth unit: AudioEnterNextStage (0x82E80-0x82F20);
 * see sounds_3.c. The original tests s for NULL after reading the sound's
 * idx through the array, so cl can't drop the test, and reloads s->idx for
 * the call. */
#include "game/sounds.h"

void AudioEnterNextStage(void)
{
    int idx = level_data->audio->entersnd;
    struct sound_data *s;

    if (idx >= 0) {
        s = &world_data->sounds[idx];
        if (world_data->sounds[idx].idx >= 0 && s && level_data->audio->namesnd >= 0 && lbl_00BED368 <= 2) {
            AudioAnyQueAdd4(1, s->idx, 224, 127, 2, -1.0f, -1.0f);
            SPEECH(level_data->audio->namesnd, -1.0f);
        }
    }
}
