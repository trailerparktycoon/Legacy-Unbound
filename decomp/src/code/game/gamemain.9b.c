/* code\game\gamemain.c, SetPlayerVars (0x470D0-0x471A0). The original walks
 * &players[i].atts.special as an int pointer and reaches state and disp_flag
 * from it, so the loop is written that way. */
#include "game/gamemain.h"
#include "shared/gamedefs.h"
#include "shared/player.h"
#include "shared/gdl_int.h"

/* From &players[i].atts.special to players[i].state and .disp_flag. */
#define SP_STATE(sp) ((sp)[-15])
#define SP_DISP_FLAG(sp) (*(short *)((char *)(sp) + 0x9A6))

void SetPlayerVars(void)
{
    int *sp;
    int nplayers, live, game, i;

    nplayers = 0;
    live = 0;
    game = 0;
    StopTime = 0;
    OldEnemyShrink = EnemyShrink;
    EnemyShrink = 1.0f;
    ActivePlayerMask = 0;
#if GDL_PTR32
    for (i = 0, sp = &players[0].atts.special;
         (int)sp < (int)&players[4].atts.special;
         sp = (int *)((char *)sp + sizeof(struct player)), i++) {
        int state = SP_STATE(sp);

        if (state != 0) {
            nplayers++;
            if (state != 2 && state != 3)
                live++;
        }
        if (state == 1 || state == 5) {
            ActivePlayerMask |= 1 << i;
            game++;
        }
        if (state == 1) {
            if (*sp & 8)
                StopTime = 1;
            if (BossType < 0 && (*sp & 0x200))
                EnemyShrink *= 0.667;
        }
        SP_DISP_FLAG(sp) = 0;
    }
#else
    /* 64-bit builds: struct player has other offsets, so walk it by name. */
    (void)sp;
    for (i = 0; i < 4; i++) {
        struct player *pp = &players[i];
        int state = pp->state;

        if (state != 0) {
            nplayers++;
            if (state != 2 && state != 3)
                live++;
        }
        if (state == 1 || state == 5) {
            ActivePlayerMask |= 1 << i;
            game++;
        }
        if (state == 1) {
            if (pp->atts.special & 8)
                StopTime = 1;
            if (BossType < 0 && (pp->atts.special & 0x200))
                EnemyShrink *= 0.667;
        }
        pp->disp_flag = 0;
    }
#endif
    SetNumPlayers(nplayers, live, game);
}
