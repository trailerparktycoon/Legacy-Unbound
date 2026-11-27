/* code\game\player.c, eleventh part: 0x679A0-0x679D5 (PlayerGiveGold).
 * ExpToLevel is parked (register allocation of its loop variables differs).
 * WriteName takes register arguments and is parked; start_magic is
 * player.11a.c; ModifyExp,
 * AddExp and IncLevel are in player_exp_whole.c. */
#include "game/player.h"

void PlayerGiveGold(int plyr, int amount)
{
    struct player *p = &players[plyr];

    p->gold += amount;
    if (p->gold > 99999)
        p->gold = 99999;
}
