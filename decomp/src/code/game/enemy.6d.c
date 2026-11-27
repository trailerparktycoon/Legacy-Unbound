/* code\game\enemy.c, continued: 0x3F3F0-0x3F4E0 (find_neighbor_milestone).
 * A static with cur in eax and numtries in ecx; statics.txt exports it for
 * the asm callers. */
#include "shared/gdl_static.h"
#include <math.h>
#include "game/enemy.h"

extern int right_path[128];
extern int MaxRightPathIndex;

typedef struct {
    float x, y, z;
} NeighborPos;

GDL_STATIC int find_neighbor_milestone(int cur, int numtries)
{
    int i, lo, hi;
    int a, b;
    float *p1;
    NeighborPos p2;

    for (i = 0; i < MaxRightPathIndex; i++) {
        if (right_path[i] == cur)
            break;
    }
    if (i >= MaxRightPathIndex)
        return -1;
    lo = i - numtries;
    if (lo < 0)
        return right_path[i + numtries];
    hi = numtries + i;
    if (hi > MaxRightPathIndex - 1)
        return right_path[lo];
    a = right_path[lo];
    b = right_path[hi];
    p1 = Milestones[a].objgrp.worldmat[3];
    p2 = *(NeighborPos *)Milestones[b].objgrp.worldmat[3];
    if (sqrt(p1[2] * p1[2] + p1[1] * p1[1] + p1[0] * p1[0]) <
        sqrt(p2.z * p2.z + p2.y * p2.y + p2.x * p2.x))
        return a;
    return b;
}

/* Stand-in caller, so cl keeps the static; objfix drops it. */
#ifdef _MSC_VER
int do_ai(int *ii)
{
    return find_neighbor_milestone(ii[0], ii[1]);
}
#endif
