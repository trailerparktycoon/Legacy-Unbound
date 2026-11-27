/* code\game\options.c, first part: 0x5DDA0-0x5DE30 (init_prefs and
 * OptionsSetup). */
#include "game/options.h"
#include "game/memcard.h"

void init_prefs(void)
{
    GamePrefs.mono_stereo = 1;
    GamePrefs.mono_stereo = ~XGetAudioFlags() & 1;
    GamePrefs.sfx_volume = 128;
    GamePrefs.music_volume = 128;
    GamePrefs.screen_dx = 0;
    GamePrefs.screen_dy = 0;
    GamePrefs.difficulty = 1;
    GamePrefs.compass = 0;
    GamePrefs.multiplayer = 0;
}

void OptionsSetup(void)
{
    AudioSetVolMusic(GamePrefs.music_volume);
    AudioSetVolSfx(GamePrefs.sfx_volume);
    AudioSetStereo(GamePrefs.mono_stereo);
    pbScreenSetAdjust(GamePrefs.screen_dx, GamePrefs.screen_dy);
}
