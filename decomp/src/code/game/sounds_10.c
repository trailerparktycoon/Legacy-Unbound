/* code\game\sounds.c: AudioSuchBravery and AudioHeroicEffort
 * (0x82DD0-0x82E50), the two cheers do_players queues. AudioWaitToExit after
 * them stays asm: it calls the static AudioWithName with an argument in
 * eax. */
#include "game/sounds.h"

extern int pantab[5];
extern int lbl_00BED368;

void AudioSuchBravery(int player)
{
    if (lbl_00BED368 <= 2)
        AudioAnyQueAdd4(1, 0x10000, 224, pantab[player], 2, -1.0f, 3.0f);
}

void AudioHeroicEffort(int player)
{
    if (lbl_00BED368 <= 2)
        AudioAnyQueAdd4(1, 0x10001, 224, pantab[player], 2, -1.0f, 3.0f);
}
