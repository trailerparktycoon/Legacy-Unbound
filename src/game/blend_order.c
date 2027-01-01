/* The order see-through things are drawn in: the farthest first, and those at
 * one distance in the scene tree's order.
 *
 * mb_objects.c fills the list as it walks the tree and sorts it by distance.
 * Its qsort leaves things at one distance wherever its steps took them, and
 * those depend on all the rest of the list: a spark that comes or goes
 * elsewhere, or an enemy that moves, turned the order of two boards round
 * that stood still, and so how they looked. The tree's order is the level
 * data's and the game's own: the same on every platform and every player's
 * console, and two things keep theirs whatever else is in the list.
 *
 * Only the list to draw from changes, which nothing in the game reads. */
#include <string.h>

#include "gdl_gamemath.h"
#include "gdl_platform.h"
#include "mb/mb_objects.h"

void qsort(void *base, unsigned int num, unsigned int width, int (*cmp)(const void *, const void *));

#define MOST 0x400 /* sort_objects, the longer of the two lists */

typedef struct {
    float distsq;
    int at; /* in the list as the walk made it */
} Key;

static int farther(const void *va, const void *vb)
{
    const Key *a = va, *b = vb;
    float d = b->distsq - a->distsq; /* CmpDist's, mb_objects.c */

    if (d > 0.0f)
        return 1;
    if (d < 0.0f)
        return -1;
    return a->at - b->at;
}

void gdl_blend_order(ViewObject *list, int count)
{
    static Key key[MOST];
    static ViewObject was[MOST];
    int i;

    gdl_draw_through();
    if (count < 2 || count > MOST)
        return;
    for (i = 0; i < count; i++) {
        key[i].distsq = list[i].distsq;
        key[i].at = i;
    }
    qsort(key, (unsigned)count, sizeof(key[0]), farther);
    for (i = 0; i < count && key[i].at == i; i++)
        ;
    if (i == count)
        return;
    memcpy(was, list, (size_t)count * sizeof(was[0]));
    for (; i < count; i++)
        list[i] = was[key[i].at];
}
