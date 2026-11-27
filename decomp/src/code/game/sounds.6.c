/* code\game\sounds.c, sixth unit: AudioPlayerEatSFX (0x83270-0x832F0);
 * see sounds_3.c. */
#include "game/sounds.h"
#include "shared/player.h"

extern int lbl_00128440[8];         /* AudioPlayerEatSFX snd_eatsfx */

void AudioPlayerEatSFX(int player, int type)
{
    int snd;
    int off = player * sizeof(struct player);

    if (RandInt(4) == 0) {
        AudioPlayerEatFood(player, type);
    } else {
        snd = lbl_00128440[*(int *)((char *)&players[0].type + off)];
        if (snd >= 0) {
            int pan = AudioAng((float *)((char *)players[0].objgrp.worldmat[3] + off));

            if (*(unsigned int *)((char *)&players[0].atts.special + off) & 0x400)
                snd = 0x61;
            AudioQueAdd4(snd, 192, pan, 66, -1.0f, 1.0f);
        }
    }
}
