/* code\game\player.c, 0x68B10-0x68B60 (_PlayerAttacking). Not matching
 * (4 bytes shorter): cl folds players+idx*0x6140 into the load, where the
 * original adds players first and then loads attack_type. Tried a player
 * pointer local. */
#include "game/player.h"

/* Whether the player is attacking: any 0 counts every attack type above 1,
 * any 1 only types 2, 5, 10 and 11 up, anything higher only 11 up. */
int PlayerAttacking(int pidx, int any)
{
    int type = players[pidx].attack_type;

    if (type >= 11)
        return 1;
    if (any <= 1 && (type == 2 || type == 5 || type == 10))
        return 1;
    if (any <= 0 && type > 1)
        return 1;
    return 0;
}
