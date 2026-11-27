/* code\game\message.c, eighth part: 0x59960-0x59A10 (end_fullscreen_inventory).
 * draw_fullscreen_inventory (0x598E0) is in message.14.c. */
#include "game/message.h"

int draw_inventory_panel(int plr);
void DefunctThreads(unsigned int Flags);
void ClockOncePerFrame(void);
void AudioQueUpdate(void);
void MBEndFrame(void);
void AudioEndGame(void);

void end_fullscreen_inventory(void)
{
    int i;
    int done;

    for (i = 0; i < 4; i++) {
        panel_fx[i] = PANEL_FX_OUT;
        panel_fx_timer[i] = 0;
    }
    do {
        DefunctThreads(-1);
        ClockOncePerFrame();
        AudioQueUpdate();
        done = 1;
        for (i = 0; i < 4; i++) {
            if (!draw_inventory_panel(i))
                done = 0;
        }
        MBEndFrame();
    } while (!done);
    for (i = 0; i < 4; i++) {
        panel_fx[i] = PANEL_FX_OUT;
        panel_fx_timer[i] = 0;
    }
    full_screen_inventory_up = 0;
    AudioEndGame();
}
