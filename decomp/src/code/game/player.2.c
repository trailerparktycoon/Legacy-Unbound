/* code\game\player.c, third part: 0x61890-0x61980 (_add_got_it). kill_got_it
 * (0x61980) takes its argument in ebx, so it waits for its callers' unit. */
#include "game/player.h"

void add_got_it(int who, int what, int value)
{
    GOT_IT *g = got_it;
    int i;

    for (i = 0; i < 24; i++, g++) {
        if (g->mode == 0)
            break;
    }
    if (i >= 24)
        return;
    switch (what) {
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
    case 10:
    case 13:
    case 15:
    case 16:
        g->mode = 1;
        g->who = who;
        g->what = what;
        g->value = value;
        g->timer = 0;
        break;
    }
}
