/* code\game\player.c, tenth part, second unit: 0x67510-0x675E6 (_PlayerSelecting,
 * _advance_ok). all_players_go_to_same_level, do_weakening, do_exit and
 * PlayerProcessSkinFX around them take register arguments and are parked. */
#include "game/player.h"

int PlayerSelecting(int plyr)
{
    int s = players[plyr].state;

    return s == 2 || s == 3;
}

int advance_ok(int plyr)
{
    int i;
    int s;

    for (i = 0; i < 4; i++) {
        if (plyr == i)
            continue;
        s = players[i].state;
        if (s == 0 || s == 2 || s == 3)
            continue;
        break;
    }
    if (i >= 4)
        return 0;
    return -1;
}
