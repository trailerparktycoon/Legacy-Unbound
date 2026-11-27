/* code\game\player.c, eleventh part, second unit: 0x67E00-0x67EB5
 * (get_display_mode). */
#include "game/player.h"

int get_display_mode(int plyr)
{
    struct player *p = &players[plyr];

    switch (p->state) {
    case 1:
    case 4:
    case 5:
        if (game_mode != 0x4012)
            goto one;
        return 5;
    case 2:
        switch (p->mstate) {
        case 3:
            return 3;
        case 1:
        case 2:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        one:
            return 1;
        case 4:
            return 6;
        }
        return 0;
    case 3:
        return 2;
    case 11:
        return 10;
    }
    return 0;
}
