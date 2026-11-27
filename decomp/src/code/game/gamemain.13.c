/* code\game\gamemain.c: 0x46920-0x46B50 (init_wave_timer), the wave
 * sandglass's blits. Non-matching: the original sign-extends the
 * negated flags byte straight into the hide register; ours zero-extends
 * into eax and moves it, and the loop entry pads differently. */
#include "game/gamemain_hud.h"

void init_wave_timer(void)
{
    int hide;
    int i;
    int tex;

    if (level_data->flags & 4)
        WaveTimer = WaveTimerMax = (AuxLevels & 0x10) ? 100.99f : (float)(level_data->wavetime + 0.99);
    WaveComplete = 0;
    SandglassBlit[0] = MBNewBlit(0, 0, 1, 1, -1, -1);
    SandglassBlit[1] = MBNewBlit(0, 0, 1, 24, -1, -1);
    SandglassBlit[2] = MBNewBlit(0, 0, 1, 106, -1, -1);
    SandglassBlit[3] = MBNewBlit(0, 0, 63, 58, -1, -1);
    MBBlitSetZ(SandglassBlit[0], 63913.0f);
    MBBlitSetZ(SandglassBlit[1], 63911.0f);
    MBBlitSetZ(SandglassBlit[2], 63911.0f);
    MBBlitSetZ(SandglassBlit[3], 63912.0f);
    if (!(AuxLevels & 0x10))
        hide = ((unsigned)(char)~*(char *)level_data & 4) >> 2;
    else
        hide = 1;
    for (i = 0; i < 4; i++)
        MBBlitSetHide(SandglassBlit[i], hide);
    MBBlitSetHide(SandglassBlit[3], 1);
    tex = MBOX_FindTexture_Err(lbl_0011D73C, 0, 1);
    MBBlitSetTex(SandglassBlit[0], tex, 0);
    tex = MBOX_FindTexture_Err(lbl_0011D744, 0, 1);
    MBBlitSetTex(SandglassBlit[1], tex, 0);
    tex = MBOX_FindTexture_Err(lbl_0011D750, 0, 1);
    MBBlitSetTex(SandglassBlit[2], tex, 0);
    tex = MBOX_FindTexture_Err(lbl_0011D75C, 0, 1);
    MBBlitSetTex(SandglassBlit[3], tex, 0);
    MBBlitSetCrop(SandglassBlit[1], -1.0f, -1.0f, 0.1796875f, 0.5f);
    MBBlitSetSize(SandglassBlit[1], 0, 41);
    MBBlitSetCrop(SandglassBlit[2], -1.0f, -1.0f, 0.8203125f, 1.0f);
    MBBlitSetSize(SandglassBlit[2], 0, 23);
}
