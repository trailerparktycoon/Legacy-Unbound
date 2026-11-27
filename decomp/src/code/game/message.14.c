/* code\game\message.c, fourteenth part: 0x598E0-0x59960 (draw_fullscreen_inventory). */
#include "game/message.h"

int draw_inventory_panel(int plr);
void init_panel_blits(int plr);

void draw_fullscreen_inventory(void)
{
    int i;

    if (fire_image[0])
        return;
    if (!full_screen_inventory_up) {
        for (i = 0; i < 4; i++) {
            panel_fx[i] = PANEL_FX_NORMAL;
            panel_fx_timer[i] = 0;
            panel_blits.panel[i][0] = 0;
            panel_blits.set_b[i][0] = 0;
            init_panel_blits(i);
        }
    }
    for (i = 0; i < 4; i++)
        draw_inventory_panel(i);
    full_screen_inventory_up = 1;
}
