/* code\game\world.c, FindWorldAnimNode (0x8D420-0x8D4F0), after world_2.c.
 * It reads WorldInfo's world anims and objects, which are host copies on
 * 64-bit builds (world.1b.c). */
#include <math.h>
#include "shared/world.h"

void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);

struct mbnode *FindWorldAnimNode(float *pos, float rad)
{
    float tmat[4][4];
    float mindist;
    struct worldobj *res;
    int i;

    mindist = rad;
    res = 0;
    for (i = 0; i < WorldInfo.nworldanims; i++) {
        if (WorldInfo.worldanims[i].seqinfo) {
            struct worldobj *wobj;
            float dx, dy, dz, dist;

            wobj = &WorldInfo.wobjs[WorldInfo.worldanims[i].wobjidx];
            GetWorldMat(wobj->nodeptr, tmat, 0);
            dx = tmat[3][0] - pos[0];
            dy = tmat[3][1] - pos[1];
            dz = tmat[3][2] - pos[2];
            dist = sqrt(dx * dx + dy * dy + dz * dz);
            if (dist < mindist) {
                mindist = dist;
                res = wobj;
            }
        }
    }
    return res ? res->nodeptr : 0;
}
