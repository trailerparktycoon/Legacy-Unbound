/* The order see-through things are drawn in (blend_order.c): the farthest
 * first, those at one distance as the walk of the scene listed them, and
 * the same whatever else is in the list. */
#include <stdio.h>
#include <string.h>

#include "../blend_order.c"

static int failures, told;

void gdl_draw_through(void) { told++; }

#define SEEN(x) ((x) ? (void)0 : (void)(failures++, fprintf(stderr, "%s:%d: not so: %s\n", __FILE__, __LINE__, #x)))

static ViewObject list[MOST + 1];
static int n;

/* clipmask: which thing it is; the matrix is told apart by it too. */
static void add(float distsq, int what)
{
    memset(&list[n], 0, sizeof(list[n]));
    list[n].distsq = distsq;
    list[n].clipmask = what;
    list[n++].mat[3][0] = (float)what;
}

static int place(int what)
{
    int i;

    for (i = 0; i < n; i++)
        if (list[i].clipmask == what)
            return list[i].mat[3][0] == (float)what ? i : -1;
    return -1;
}

static unsigned roll(void)
{
    static unsigned s = 1;

    return (s = s * 1103515245u + 12345u) >> 16;
}

int main(void)
{
    int run, i;

    n = 0;
    add(1.0f, 1), add(9.0f, 2), add(-20000.0f, 3), add(4.0f, 4);
    gdl_blend_order(list, n);
    SEEN(told == 1);
    SEEN(place(2) == 0 && place(4) == 1 && place(1) == 2 && place(3) == 3);

    /* A gate of three pieces at one distance among sparks that come, go and
     * move: its pieces keep their order. */
    for (run = 0; run < 2000; run++) {
        int around = (int)(roll() % 90), before = (int)(roll() % 40);

        n = 0;
        for (i = 0; i < before; i++)
            add((float)(roll() % 50), 100 + i);
        add(37.5f, 1), add(37.5f, 2), add(37.5f, 3);
        for (i = 0; i < around; i++)
            add((float)(roll() % 50), 200 + i);
        gdl_blend_order(list, n);
        SEEN(place(2) == place(1) + 1 && place(3) == place(2) + 1);
        for (i = 1; i < n; i++) {
            SEEN(list[i - 1].distsq >= list[i].distsq);
            SEEN(list[i - 1].distsq != list[i].distsq || list[i - 1].clipmask < list[i].clipmask);
        }
    }

    /* The longest list, all at one distance: as it was. */
    n = 0;
    for (i = 0; i < MOST; i++)
        add(2.0f, i);
    gdl_blend_order(list, n);
    for (i = 0; i < MOST; i++)
        SEEN(list[i].clipmask == i);
    told = 0;
    gdl_blend_order(list, 0); /* told of all the same: the solid things are done */
    SEEN(told == 1);
    gdl_blend_order(list, 1);
    SEEN(list[0].clipmask == 0);

    if (failures)
        return 1;
    printf("blend_order: ok\n");
    return 0;
}
