/* code\game\glue.c, continued: 0x4B790-0x4B810 (LoadModel), not matching yet
 * (Parked in docs/matching.md). Same code as the original but for three
 * branch targets: the exits that skip the `*atreelist = 0` branch jump to
 * that branch's epilogue here, to the shared one in the original. */
#include "game/glue.h"

/* The "anim" literals, one per use, in glue.obj's .data. */
extern char str_0011E2C8[];
extern char str_0011E2D0[];

int LoadModel(char *dir, struct atreelist **atreelist, int dotexmodinit, int preload_model)
{
    if (preload_model < 0)
        preload_model = MBOX_LoadModel(dir);
    if (atreelist) {
        if (FileExists(dir, str_0011E2C8)) {
            *atreelist = AllocFile(dir, str_0011E2D0);
            SetupAtreeList(*atreelist, preload_model, -1);
            if (*atreelist && dotexmodinit)
                InitTexMods(*atreelist, preload_model);
        } else {
            *atreelist = 0;
        }
    }
    return preload_model;
}
