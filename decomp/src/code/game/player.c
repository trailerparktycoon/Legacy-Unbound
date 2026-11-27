/* code\game\player.c, first part: 0x61390-0x61530 (mini_inventory_reset to
 * mini_inventory_find_previous_selectable_item). mini_inventory_set_blithide
 * and set_all_blithides are empty and /OPT:ICF folded them away. */
#include "game/player.h"

extern char lbl_00123418[];

void mini_inventory_reset(void)
{
    mini_inv_model = 0;
    mini_inv_model = MBOX_LoadModelFixed(lbl_00123418, 0, 0, 0, -1);
    ShopLoadData();
}

void mini_inventory_set_selection_info(int plyr, int selected_item)
{
    struct player *pp = &players[plyr];
    int i;

    for (i = 0; i < mini_inv_item_count; i++) {
        mini_inventory_states[plyr].label_string = mini_inv_items[i].name;
        if ((mini_inv_items[i].specialflags & pp->powerups[selected_item].specialflags) ==
                mini_inv_items[i].specialflags &&
            pp->powerups[selected_item].type == mini_inv_items[i].type)
            break;
    }
    if (i >= mini_inv_item_count)
        mini_inventory_states[plyr].label_string = mini_inv_items[mini_inv_item_count - 1].name;
}

int mini_inventory_find_next_selectable_item(int plyr)
{
    struct player *pp = &players[plyr];
    int i = mini_inventory_states[plyr].selection;
    int n = 0;

    i++;
    if (i >= 31)
        i = 0;
    while (pp->powerups[i].timeleft == 0.0) {
        i++;
        n++;
        if (i >= 31)
            i = 0;
        if (n >= 31)
            return -1;
    }
    return i;
}

int mini_inventory_find_previous_selectable_item(int plyr)
{
    struct player *pp = &players[plyr];
    int i = mini_inventory_states[plyr].selection;
    int n = 0;

    if (i >= 0)
        i--;
    if (i == -1)
        i = 30;
    while (pp->powerups[i].timeleft == 0.0) {
        i--;
        n++;
        if (i == -1)
            i = 30;
        if (n >= 31)
            return -1;
    }
    return i;
}

/* mini_inventory_draw_label and mini_inventory_update follow in player.18.c and player.18b.c. */
