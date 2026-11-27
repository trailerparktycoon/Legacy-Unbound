/* code\game\message.c, fourth part: 0x5ACC0-0x5AD90
 * (remove_inventory_panel, GetUserDialogResponse). */
#include "game/message.h"

void remove_inventory_panel(int plr)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (panel_blits.panel[plr][i])
            MBRemoveBlit(panel_blits.panel[plr][i]);
        panel_blits.panel[plr][i] = 0;
    }
    for (i = 0; i < 12; i++) {
        if (panel_blits.set_b[plr][i])
            MBRemoveBlit(panel_blits.set_b[plr][i]);
        panel_blits.set_b[plr][i] = 0;
    }
    for (i = 0; i < 12; i++) {
        if (panel_blits.set_a[plr][i])
            MBRemoveBlit(panel_blits.set_a[plr][i]);
        panel_blits.set_a[plr][i] = 0;
    }
    for (i = 0; i < 9; i++) {
        if (panel_blits.shard[plr][i])
            MBRemoveBlit(panel_blits.shard[plr][i]);
        panel_blits.shard[plr][i] = 0;
    }
}

int GetUserDialogResponse(void)
{
    return XBOX_GetUserDialogResponse();
}
