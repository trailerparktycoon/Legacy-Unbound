/* code\game\sfx.c, seventh part: 0x7A670-0x7A6D0 (DmgFxUpdate). */
#include "game/sfx.h"

struct fxnode {
    float mat[4][4];
    float scale[3];             /* 0x40 */
};

void DmgFxUpdate(int idx, float t)
{
    struct effect *e = &Effects[idx];
    float x, y;

    if (!(e->flags & 0x20))
        return;
    x = t * 0.01;
    if (e->size <= -1.0)
        y = x;
    else
        y = 0.5 * x;
    e->dmgnode->scale[0] = x;
    e->dmgnode->scale[1] = y;
    e->dmgnode->scale[2] = x;
}
