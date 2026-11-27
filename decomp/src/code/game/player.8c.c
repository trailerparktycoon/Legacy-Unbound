/* code\game\player.c, eighth part, third unit: 0x66350-0x663A0
 * (_new_player). */
#include "game/player.h"

void clear_player(int plyr, int full);
void reset_sel_menu(int plyr);

void new_player(int plyr)
{
    struct player *pp = &players[plyr];

    clear_player(plyr, 1);
    pp->state = 2;
    pp->mstate = 0;
    pp->save.saved = -1;
    pp->save_file = -1;
    reset_sel_menu(plyr);
}
