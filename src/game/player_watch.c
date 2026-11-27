/* GDL_PLAYERS=1: a log line whenever one of the four players' slots
 * changes: state, character type and the controller index the game reads
 * it from. A headless run with a pad script then shows which players
 * joined and when, without a window (docs/pc64.md). */
#include <stdio.h>
#include <stdlib.h>

#include "shared/gamedefs.h"
#include "shared/player.h"

void gdl_player_watch(unsigned long long frame)
{
    static int on = -1;
    static int last[4][3];
    int i;

    if (on < 0) {
        const char *e = getenv("GDL_PLAYERS");
        on = e && e[0] == '1';
        for (i = 0; i < 4; i++)
            last[i][0] = last[i][1] = last[i][2] = -12345;
    }
    if (!on)
        return;
    for (i = 0; i < 4; i++) {
        const struct player *pp = &players[i];
        int now[3];
        now[0] = pp->state;
        now[1] = pp->type;
        now[2] = pp->index;
        if (now[0] == last[i][0] && now[1] == last[i][1] && now[2] == last[i][2])
            continue;
        printf("gdl: players: frame %llu: player %d state %d type %d index %d\n", frame, i + 1, now[0], now[1],
               now[2]);
        last[i][0] = now[0];
        last[i][1] = now[1];
        last[i][2] = now[2];
    }
}
