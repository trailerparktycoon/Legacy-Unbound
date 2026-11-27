/* code\game\player.c: 0x626D0-0x62890 (_PlayerUsePowerup), from player.3.c's
 * parked draft. Not matching: the original keeps ret (0) in ebp, sets eax
 * before the attributeadd > 0 test and shares the loop's epilogue for that
 * path; cl duplicates the tails. */
#include "game/player.h"
#include "game/gamemain.h"

int PlayerUsePowerup(struct player *pp, int type, int flags, float dvalue)
{
    int i;
    int v;
    int ret = 0;

    for (i = 0; i < 32; i++) {
        if (pp->powerups[i].timeleft != 0.0 && pp->powerups[i].type == type
            && (pp->powerups[i].specialflags & flags))
            break;
    }
    if (i < 32) {
        v = (int)pp->powerups[i].attributeadd;
        if (v < 0)
            return 1;
        if (CurWorld == 13)
            return v;
        if (dvalue < 0)
            pp->powerups[i].attributeadd = 0;
        else
            pp->powerups[i].attributeadd -= dvalue;
        if (pp->powerups[i].attributeadd > 0)
            ret = v;
        else {
            pp->powerups[i].timeleft = 0;
            return v;
        }
    }
    return ret;
}
