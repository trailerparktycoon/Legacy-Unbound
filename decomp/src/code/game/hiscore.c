/* code\game\hiscore.c, first part: 0x4B870-0x4B950 (InitGetName).
 * get_initials is parked (docs/matching.md); DoGetName is in hiscore_2.c. */
#include "game/hiscore.h"
#include "shared/gamedefs.h"
#include "shared/player.h"

void InitGetName(int player)
{
    struct player *p = &players[player];
    int i;

    p->getname_state = 0;
    p->getname_index = 0;
    for (i = 0; i < 7; i++) {
        if (p->save.name[i])
            p->getname_index++;
    }
    if (p->getname_index >= 5) {
        p->getname_index = 5;
        p->getname_char = p->save.name[5];
        p->save.name[5] = 0;
    } else {
        p->getname_char = '@';
    }
    if (game_mode == 0x400B && (AuxLevels & 4))
        p->state = 1;
}
