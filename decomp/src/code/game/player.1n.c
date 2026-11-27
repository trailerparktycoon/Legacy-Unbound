/* code\game\player.c, 0x61530-0x61800: mini_inventory_draw_label and
 * mini_inventory_update, the drafts that were parked in player.c. This unit
 * is mini_inventory_draw_label (0x61530-0x615B0), which matches with x
 * computed before y. mini_inventory_update is the non-matching unit
 * player.1o.c, which includes this file:
 * - mini_inventory_update (0x615B0): the original keeps pp in a stack slot,
 *   plyr in ebp, plyr * 5 in esi (scaled by 8 in each address) and
 *   &state in edi; cl keeps pp in ebp and plyr * 40 in esi, with no state
 *   pointer. */
#include "game/player.h"

void mini_inventory_draw_label(int plyr)
{
    char *label = mini_inventory_states[plyr].label_string;
    int x, y;

    if (label) {
        x = mini_inventory_states[plyr].center_x[0] + 12;
        y = mini_inventory_states[plyr].center_y[0] - mini_inventory_states[plyr].transition_counter + 0x67;
        switch (players[plyr].powerup_states[mini_inventory_states[plyr].selection]) {
        case 1:
        case 3:
            DrawTextScaled(x, y, 6, 0xFFFFFF, 0.45f, label);
            break;
        case 2:
            DrawGlowText(x, y, 0.45f, label);
            break;
        }
    }
}

void mini_inventory_update(int plyr)
{
    int sel;
    unsigned char changed;
    struct player *pp = &players[plyr];

    if (game_mode != 0x4010 || paused)
        return;
    changed = 0;
    if (mini_inventory_states[plyr].state == 1) {
        if (pp->powerups[mini_inventory_states[plyr].selection].timeleft == 0.0 ||
            (PlayerControl[plyr].edges & 0x10000000)) {
            AudioCursorH();
            changed = 1;
            sel = mini_inventory_find_previous_selectable_item(plyr);
            if (sel == -1) {
                mini_inventory_states[plyr].state = 3;
                mini_inventory_states[plyr].transition_counter = 0;
            } else
                mini_inventory_states[plyr].selection = sel;
        }
        if (PlayerControl[plyr].edges & 0x20000000) {
            AudioCursorH();
            changed = 1;
            mini_inventory_states[plyr].selection = mini_inventory_find_next_selectable_item(plyr);
            if (mini_inventory_states[plyr].selection == -1) {
                mini_inventory_states[plyr].state = 3;
                mini_inventory_states[plyr].transition_counter = 0;
            }
        }
        if (PlayerControl[plyr].edges & 0x40000000) {
            AudioCursorSelect();
            pp->powerup_states[mini_inventory_states[plyr].selection] =
                pp->powerup_states[mini_inventory_states[plyr].selection] == 2 ? 3 : 2;
        }
        if (PlayerControl[plyr].edges < 0 && mini_inventory_states[plyr].state == 1) {
            AudioCursorV();
            mini_inventory_states[plyr].state = 3;
            changed = 1;
            mini_inventory_states[plyr].transition_counter = 0;
        }
    } else if (PlayerControl[plyr].edges & 0x40000000) {
        AudioCursorV();
        if (mini_inventory_states[plyr].state == 0) {
            if (mini_inventory_states[plyr].selection == -1) {
                sel = mini_inventory_find_previous_selectable_item(plyr);
                if (sel >= 0) {
                    mini_inventory_states[plyr].selection = sel;
                    mini_inventory_set_selection_info(plyr, sel);
                }
            }
            if (mini_inventory_states[plyr].selection >= 0) {
                mini_inventory_states[plyr].state = 2;
                changed = 1;
                mini_inventory_states[plyr].transition_counter = 0;
            }
        }
    }
    switch (mini_inventory_states[plyr].state) {
    case 1:
        mini_inventory_draw_label(plyr);
        if (changed)
            mini_inventory_set_selection_info(plyr, mini_inventory_states[plyr].selection);
        break;
    case 2:
        if (mini_inventory_states[plyr].transition_counter < 0x80) {
            mini_inventory_states[plyr].transition_counter += vb_elapsed * 4;
            if (mini_inventory_states[plyr].transition_counter > 0x80)
                mini_inventory_states[plyr].transition_counter = 0x80;
        } else
            mini_inventory_states[plyr].state = 1;
        break;
    case 3:
        if (mini_inventory_states[plyr].transition_counter < 0x80) {
            mini_inventory_states[plyr].transition_counter += vb_elapsed * 4;
            if (mini_inventory_states[plyr].transition_counter > 0x80)
                mini_inventory_states[plyr].transition_counter = 0x80;
        } else
            mini_inventory_states[plyr].state = 0;
        break;
    }
}
