/* code\game\gamemain.c: 0x46B50-0x46F40 (modify_sandglass and
 * do_wave_timer), the wave sandglass. init_wave_timer, between the two
 * units, is parked (docs/matching.md). */
#include "game/gamemain_hud.h"

void modify_sandglass(float total, float cur)
{
    float uprate;

    uprate = (total - cur) / total;
    MBBlitSetCrop(SandglassBlit[1], -1.0f, -1.0f, (uprate * 41.0 + 23.0) / 128.0, -1.0f);
    MBBlitSetSize(SandglassBlit[1], 0, 41 - Round(uprate * 39.0));
    MBBlitSetY(SandglassBlit[1], Round(uprate * 39.0) + 24);
    MBBlitSetCrop(SandglassBlit[2], -1.0f, -1.0f, (105.0 - uprate * 38.0) / 128.0, -1.0f);
    MBBlitSetSize(SandglassBlit[2], 0, Round(uprate * 38.0) + 23);
    MBBlitSetY(SandglassBlit[2], 106 - Round(uprate * 38.0));
}

void do_wave_timer(void)
{
    int running;
    int old;
    int t;
    int i;

    running = !start_of_stage_flag;
    if (!(AuxLevels & 0x10)) {
        if (running && (level_data->flags & 4) && SandglassBlit[3])
            MBBlitSetHide(SandglassBlit[3], 0);
        if (level_data->wavetime + 1.0f < WaveTimer)
            WaveTimer = WaveTimerMax = 5.0f;
    }
    if (!(level_data->flags & 4) || (paused | help) || (AuxLevels & 4) || !running)
        return;
    old = (int)WaveTimer;
    WaveTimer -= SPF;
    if (WaveTimer <= 0.0) {
        for (i = 0; i < 4; i++) {
            if (SandglassBlit[i]) {
                MBRemoveBlit(SandglassBlit[i]);
                SandglassBlit[i] = 0;
            }
        }
        WaveTimer = 0;
        if ((AuxLevels & 0x10) && (menu_wave & 0xFFFFFF00) == 0xC00) {
            skip_wave = 2;
            for (i = 0; i < 4; i++) {
                if (players[i].state) {
                    restore_pos[i][0] = players[i].objgrp.worldmat[3][0];
                    restore_pos[i][1] = players[i].objgrp.worldmat[3][1];
                    restore_pos[i][2] = players[i].objgrp.worldmat[3][2];
                }
            }
        } else {
            skip_wave = 13;
        }
        init_got_it();
        return;
    }
    if (!WaveComplete && old != (t = (int)WaveTimer)) {
        AudioSecretTimer(t);
        if (t == 8)
            AudioTimeRunsOut();
        else if (t <= 5 && !skip_wave)
            AudioCountDown(t);
    }
    modify_sandglass(WaveTimerMax * 60.0, WaveTimer * 60.0);
    if (AuxLevels & 0x10)
        DrawText(-256, 8, 6, 0xFFFFFF, lbl_0011D768, (double)(WaveTimerMax - WaveTimer));
}
