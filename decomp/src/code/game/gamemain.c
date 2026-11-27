/* code\game\gamemain.c, first part: 0x46F40-0x470D0 (SetMaxFPS to
 * CheckSoftReset). */
#include "game/gamemain.h"
#include "shared/gamedefs.h"
#include "shared/gauntworld.h"
#include "shared/player.h"

int SetMaxFPS(int fps)
{
    int old = oldfps;

    oldfps = fps;
    return old;
}

int next_world(void)
{
    int recorded = skip_wave >= 13 && skip_wave < 0x10000;
    int skipped = 0;
    int wave;

    if (skip_wave >= 2)
        skipped = 1;
    if (recorded) {
        wave = recorded_wave;
        skipped = 1;
    } else if (game_wave < 0) {
        wave = Options.startwave;
        if ((wave & ~0xFF) >= 0xE00)
            wave = first_wave;
        skip_wave = wave + 0x10000;
        skipped = 1;
    } else {
        int i;

        wave = -1;
        for (i = 0; i < 4; i++) {
            if (players[i].state != 0 && players[i].state != 2 &&
                wave < players[i].next_level)
                wave = players[i].next_level;
        }
        if (wave < 0)
            wave = TowerWave;
        if ((wave & ~0xFF) >= 0xE00)
            wave = first_wave;
    }
    LoadWorldData(wave);
    if (!skipped && !(level_data->enabled & 1)) {
        wave = NextWorldLevel(1);
        LoadWorldData(wave);
    }
    return wave;
}

int CheckSoftReset(void)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (soft_reset[i] > 120)
            menu_on = 1;
    }
    return menu_on;
}
