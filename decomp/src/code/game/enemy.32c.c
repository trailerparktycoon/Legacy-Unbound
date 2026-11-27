/* code\game\enemy.c, continued: 0x41770-0x41830 (check_vacancy). A static
 * with ii in ecx and pos in esi; statics.txt exports it for the asm
 * callers. The test starts from the collision position at pos's height. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"

int EnemyCollideEnemy(int ii, float *p1, float *p2, float *colp, float rad,
                      float hheight, int *slide);
struct item *ItemCollide(float *p1, float *p2, float *colp, float rad, int flag);
int EnemyItemCollision(int a, struct item *b);
int FastWallCollide(float *startp, float *endp, float *collp, int nocol);

GDL_STATIC int check_vacancy(int ii, float *pos)
{
    struct enemy *e = &enemies[ii];
    float q[3];
    float r = e->rad + 0.1;
    float h = e->hht + 0.1;
    struct item *hit;
    int ret = -1;

    q[0] = e->objgrp.coll_pos[0];
    q[2] = e->objgrp.coll_pos[2];
    q[1] = pos[1];
    if (EnemyCollideEnemy(ii, q, pos, 0, r, h, 0) >= 0) {
        ret = 0;
    } else {
        hit = ItemCollide(q, pos, 0, r, 0);
        if (hit && EnemyItemCollision(-1, hit))
            ret = 0;
        else if (FastWallCollide(q, pos, 0, 2))
            ret = 0;
    }
    return ret;
}

/* Stand-in caller, so cl keeps the static; objfix drops it. */
#ifdef _MSC_VER
int do_ai(int ii)
{
    float p[3];

    p[0] = p[1] = p[2] = 0;
    return check_vacancy(ii, p);
}
#endif
