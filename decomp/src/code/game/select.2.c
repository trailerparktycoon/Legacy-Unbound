/* code\game\select.c, second part: 0x75A00-0x760DF. */
#include "shared/player.h"
#include "game/hiscore.h"

extern int active_players;
void new_player(int player);

int check_active_players(void)
{
    int i;
    int n = 0;
    struct player *p = players;

    new_menu_accept(-1, 1);
    for (i = 0; i < 4; i++, p++) {
        if (p->state == 0 && (active_players & (1 << i))) {
            new_player(i);
            n++;
        }
    }
    return n;
}

int other_players_next_level(int me)
{
    int i;
    struct player *p = players;

    for (i = 0; i < 4; i++, p++) {
        if (i != me && (p->state == 1 || p->state == 5 || p->state == 4))
            return p->next_level;
    }
    return players[me].next_level;
}
