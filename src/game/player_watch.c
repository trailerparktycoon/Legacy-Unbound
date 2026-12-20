/* GDL_PLAYERS=1: a log line whenever one of the four players' slots
 * changes: state, character type and the controller index the game reads
 * it from. A headless run with a pad script then shows which players
 * joined and when, without a window (docs/pc64.md). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shared/gamedefs.h"
#include "shared/mb_node.h"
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

/* GDL_GOTO=x,y,z@N: on frame N, player 1 is moved to x, z, standing on the
 * floor under x, y, z (FloorPos; y where there is none). A debug aid for
 * pictures of a place a new character can't walk to (LU #6: the Forsaken
 * Province's gate, 36.5,0,-105 in the Tower, behind 15 orange crystals).
 * The camera follows the player there. Nothing happens unless it is set. */
float FloorPos(float *pos, float defy, float rad, int nocol);

void gdl_player_goto(unsigned long long frame)
{
    static int on = -1;
    static float to[3];
    static unsigned long long at;
    struct player *pp = &players[0];

    if (on < 0) {
        const char *e = getenv("GDL_GOTO");
        on = e && sscanf(e, "%f,%f,%f@%llu", &to[0], &to[1], &to[2], &at) == 4;
    }
    if (!on || frame != at)
        return;
    to[1] = FloorPos(to, to[1], 0.2f, 0) + 0.1f;
    printf("gdl: goto: frame %llu: player 1 from %.2f %.2f %.2f to %.2f %.2f %.2f\n", frame,
           pp->objgrp.worldmat[3][0], pp->objgrp.worldmat[3][1], pp->objgrp.worldmat[3][2], to[0], to[1], to[2]);
    /* Each copy the game keeps: the model node's matrix (the world matrix
     * is rebuilt from it each frame; its row 3, in world space),
     * the world matrix, the root and the last positions. */
    if (pp->objgrp.node)
        memcpy(pp->objgrp.node->mat[3], to, sizeof to);
    memcpy(pp->objgrp.worldmat[3], to, sizeof to);
    memcpy(pp->rootpos, to, sizeof to);
    memcpy(pp->prevpos, to, sizeof to);
}
