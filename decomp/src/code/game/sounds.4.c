/* code\game\sounds.c, fourth unit: AudioRuneIsNear and AudioRuneGetCloser
 * (0x82D50-0x82DD0); see sounds_3.c. AudioSuchBravery and AudioHeroicEffort
 * after them are sounds_10.c. AudioWithName before it (the
 * register-argument static, player in eax; its callers AudioHasItem,
 * AudioWelcome, AudioWelcomeBack, AudioNeedFood and AudioWaitToExit) is
 * parked: the player comes out in ecx here and the name and colour
 * variables swap registers. */
#include "game/sounds.h"

void AudioRuneIsNear(float *pos)
{
    int pan = AudioAng(pos);

    if (lbl_00BED368 <= 2)
        AudioAnyQueAdd4(1, 0x20034, 224, pan, 2, -1.0f, 3.0f);
}

void AudioRuneGetCloser(float *pos)
{
    int pan = AudioAng(pos);

    if (lbl_00BED368 <= 2)
        AudioAnyQueAdd4(1, 0x20033, 224, pan, 2, -1.0f, 3.0f);
}
