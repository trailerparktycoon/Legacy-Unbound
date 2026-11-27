/* code\game\player.c, thirty-first part: ExpToLevel (0x679E0-0x67A25). */
#include "game/player.h"

/* Experience needed for a level. */
#define EXP_FOR_LEVEL(l) \
    ((l) <= 60 ? ((l) * 30 + 1000) * ((l) - 1) : (l) * 0x11f8 - 0x1b0d0)

int ExpToLevel(int xp)
{
    int lv;

    for (lv = 99; lv > 0; lv--) {
        if (xp >= EXP_FOR_LEVEL(lv))
            return lv;
    }
    return 1;
}
