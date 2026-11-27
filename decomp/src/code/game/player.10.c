/* code\game\player.c, tenth part: 0x67070-0x67127 (_OtherPlayerOnOtherMovingObject,
 * _PlayerOnMovingObject). _do_heal_players before it is parked (cl wants a
 * third 4-byte frame slot that no local reproduces); anybody_playing after
 * it matches but is a static with no caller in this unit, which cl drops. */
#include "game/player.h"
#include "shared/world.h"

extern int game_mode;


int OtherPlayerOnOtherMovingObject(int self, struct worldobj *wobj)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (i != self && players[i].state == 1 && players[i].floor_wobj
            && players[i].floor_wobj != wobj && players[i].floor_wobj->nodeptr
            && (players[i].floor_wobj->flags & 0x4000))
            return 1;
    }
    return 0;
}

int PlayerOnMovingObject(void)
{
    int i;
    struct worldobj *wo;
    int flags;

    if (game_mode != 0x4010)
        return 0;
    for (i = 0; i < 4; i++) {
        if (players[i].state == 1 && players[i].floor_wobj) {
            wo = players[i].floor_wobj;
            if (wo->nodeptr) {
                flags = wo->flags;
                if (wo->parent)
                    flags |= wo->parent->flags;
                if ((flags & 0x1000) && (flags & 0x8000000) && (flags & 0x300000))
                    return i + 1;
            }
        }
    }
    return 0;
}
