/* code\game\message.c, third part: 0x59890-0x598E0 (init_inventory_panel,
 * end_inventory_panel). draw_fullscreen_inventory is in message.14.c. */
#include "game/message.h"

void init_inventory_panel(int i)
{
    panel_fx[i] = PANEL_FX_NORMAL;
    panel_fx_timer[i] = 0;
    panel_blits.panel[i][0] = 0;
    panel_blits.set_b[i][0] = 0;
}

void end_inventory_panel(int i)
{
    panel_fx[i] = PANEL_FX_OUT;
    panel_fx_timer[i] = 0;
}
