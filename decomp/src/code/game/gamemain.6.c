/* code\game\gamemain.c: 0x465B0-0x46920 (init_thermometer and
 * modify_thermometer), the rune thermometer. */
#include "game/gamemain_hud.h"

void init_thermometer(void)
{
    int hide;
    int i;
    int tex;
    float x, y, z;
    struct player *pp;

    hide = 1;
    hot_voice2 = 0;
    hot_voice1 = 0;
    if ((game_mode & 0x4000) && RuneItem) {
        /* The original ends the loop on a signed compare of the pointer. */
        for (i = 0, pp = players; (intptr_t)pp < (intptr_t)&players[4]; pp++, i++) {
            if (PlayerHasRune(i, INFO_VALUE(RuneItem->info))) {
                hide = 1;
                break;
            }
            if (CurWorld == 8) {
                if (pp->save.waves[pp->alttype][8] & 4)
                    hide = 0;
            } else if (PlayerHasShard(i, GetWorldOrder(5))) {
                hide = 0;
            }
        }
    }
    ThermoBlit[0] = MBNewBlit(0, 0, 392, -1, -1, -1);
    ThermoBlit[1] = MBNewBlit(0, 0, 392, -1, -1, -1);
    MBBlitSetZ(ThermoBlit[0], 63912.0f);
    MBBlitSetZ(ThermoBlit[1], 63911.0f);
    MBBlitSetHide(ThermoBlit[0], hide);
    MBBlitSetHide(ThermoBlit[1], hide);
    tex = MBOX_FindTexture_Err(lbl_0011D724, 0, 1);
    MBBlitSetTex(ThermoBlit[0], tex, 0);
    tex = MBOX_FindTexture_Err(lbl_0011D730, 0, 1);
    MBBlitSetTex(ThermoBlit[1], tex, 0);
    MBBlitSetCrop(ThermoBlit[1], -1.0f, -1.0f, 0.7890625f, 1.0f);
    MBBlitSetSize(ThermoBlit[1], 0, 27);
    x = WorldInfo.worldsize[0];
    y = WorldInfo.worldsize[1];
    z = WorldInfo.worldsize[2];
    therm_const = 1.0 / (sqrt(x * x + y * y + z * z) * 0.7);
}

void modify_thermometer(float *spos, float *ppos)
{
    float dist;
    float x, y, z;
    float d;

    if (MBBlitGetHide(ThermoBlit[0]) || !RuneItem) {
        MBBlitSetHide(ThermoBlit[0], 1);
        MBBlitSetHide(ThermoBlit[1], 1);
        return;
    }
    x = spos[0] - ppos[0];
    y = spos[1] - ppos[1];
    z = spos[2] - ppos[2];
    d = sqrt(x * x + y * y + z * z) - 8.0;
    d *= therm_const;
    d = 1.0 - (d < 0 ? 0.0 : (d > 1.0 ? 1.0 : d));
    dist = 1.0 - d * d;
    if (!hot_voice2 && dist < 0.25) {
        hot_voice2 = 1;
        AudioRuneGetCloser(ppos);
    } else if (!hot_voice1 && dist < 0.025) {
        hot_voice1 = 1;
        AudioRuneIsNear(ppos);
    }
    MBBlitSetCrop(ThermoBlit[1], -1.0f, -1.0f, (101.0 - (1.0 - dist) * 73.0) / 128.0, -1.0f);
    MBBlitSetSize(ThermoBlit[1], 0, Round((1.0 - dist) * 73.0) + 27);
    MBBlitSetY(ThermoBlit[1], 102 - Round((1.0 - dist) * 73.0));
}
