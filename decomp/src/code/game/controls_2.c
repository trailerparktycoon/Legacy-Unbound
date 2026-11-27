/* code\game\controls.c, a second run: new_menu_back and active_player_edge
 * (0x2FF30-0x2FFB0), after the parked controls_remove_active_player. */
#include "shared/playercontrol.h"
#include "shared/player.h"

int and_edges(int mask);

#define BACK_MASK 0x8080000

/* controls.c's new_ctrl, which new_menu_back inlines. */
static int new_ctrl(int mask, int hc)
{
    if (hc == -1)
        return and_edges(mask);
    if (PlayerControl[hc].edges & mask)
        return hc + 1;
    return 0;
}

int new_menu_back(int hc)
{
    int ret = new_ctrl(BACK_MASK, hc);
    if (ret)
        return ret;
    return 0;
}

int active_player_edge(int mask)
{
    int i;
    for (i = 0; i < 4; i++)
        if (players[i].state && (PlayerControl[i].edges & mask))
            return 1;
    return 0;
}
