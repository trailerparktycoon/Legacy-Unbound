/* code\game\sounds.c: AudioWaitToExit (0x82E50-0x82E80), from sounds_whole.c
 * (cc.py drops the functions outside this unit's range), as it calls the
 * register-argument static AudioWithName. */
#include "sounds_whole.c"

extern int lbl_00BD4C00;

void AudioWaitToExit(int plyr)
{
    AudioWithName(5.0f, -1, plyr, lbl_00BD4C00 == 13 ? 0x30014 : 0x2000C, -1);
}
