/* code\game\hiscore.c, second part: 0x4BCA0-0x4BDD0 (DoGetName). */
#include <string.h>
#include "game/hiscore.h"
#include "shared/gamedefs.h"
#include "shared/player.h"

#pragma intrinsic(strcpy)

int get_initials(int pnum);

int DoGetName(int player)
{
    struct player *p = &players[player];
    int ret = 0;

    if (Options.skip & 1) {
        strcpy(p->save.name, default_names[RandInt(20)]);
        return -1;
    }
    if (p->getname_state == 0) {
        ret = get_initials(player);
        if (ret > 0) {
            p->getname_state = 1;
            p->timer.name = 60;
            ret = 0;
            if (p->save.name[0] == 0)
                strcpy(p->save.name, default_names[RandInt(20)]);
        }
    } else {
        p->timer.name -= vb_elapsed;
        if (p->timer.name < 0) {
            ret = 1;
            p->timer.name = 0;
        } else if (p->timer.name & 0x10)
            DrawTextScaled(-hs_name_cx[player], 0x154, 7, flash_pal[player], 0.75f,
                           p->save.name);
    }
    return ret;
}
