/* code\game\enemy.c, continued: 0x3FDD0-0x3FFA0 (EnemyWorldDamage and
 * EnemyCollideWalls). Both are statics with register arguments that
 * statics.txt exports for do_enemy_collide and EnemyCollideFloor, which are
 * still asm or in enemy.8.c. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "game/enemy.h"
#include "game/worldcol.h"

#pragma auto_inline(off)

extern float enemy_wall_collp[3];
extern struct worldobj *enemy_wall_colobj;
int WorldObjGetAllFlags(struct worldobj *wobj);
float NormalVector2D(float *v);
void damage_enemy(struct enemy *e_ptr, float damage, int player, int type,
                  float *hitpos, float *damagedir, int audio);

GDL_STATIC void EnemyWorldDamage(struct enemy *ep, struct worldobj *wobj,
                                 float *epos, float *colpos)
{
    float kbdir[3];
    int flags = WorldObjGetAllFlags(wobj);
    int dtype;

    if (ep->type == 27)
        return;
    dtype = flags & 0xF0000;
    if (!dtype)
        return;
    if ((flags & 0x2000000) && !(flags & 0x8000000))
        return;
    kbdir[0] = epos[0] - colpos[0];
    kbdir[1] = 0;
    kbdir[2] = epos[2] - colpos[2];
    NormalVector2D(kbdir);
    switch (dtype) {
    case 0x10000:
        damage_enemy(ep, 5.0f, -1, 0, colpos, kbdir, 1);
        break;
    case 0x20000:
        damage_enemy(ep, 5.0f, -1, 0x10, colpos, kbdir, 1);
        break;
    case 0x30000:
    case 0x40000:
    case 0x50000:
        damage_enemy(ep, 15.0f, -1, 0x20, colpos, kbdir, 1);
        break;
    }
}

GDL_STATIC int EnemyCollideWalls(struct enemy *ep, float *ppos, float *dpos,
                                 float erad)
{
    float npos[4];

    erad *= 1.5;
    npos[0] = ppos[0] + dpos[0];
    npos[1] = ppos[1] + dpos[1];
    npos[2] = ppos[2] + dpos[2];
    enemy_wall_colobj = EnemyWallCollide(ppos, npos, enemy_wall_collp, erad);
    if (enemy_wall_colobj) {
        EnemyWorldDamage(ep, enemy_wall_colobj, ppos, enemy_wall_collp);
        if (!(enemy_wall_colobj->flags & 0x38)) {
            if (!(ep->ai_flags & 1) &&
                SlideAlongWall(ppos, dpos, enemy_wall_collp, wall_col.mat[1], erad) < 0) {
                dpos[2] = 0;
                dpos[0] = 0;
                return 2;
            }
            return 1;
        }
    }
    return 0;
}

/* Stand-in for the caller (enemy.8.c) so cl keeps the statics; objfix drops
 * it. 64-bit builds use the real do_enemy_collide. */
#ifdef _MSC_VER
int do_enemy_collide(int i, float moveamt)
{
    float ppos[4];

    return EnemyCollideWalls(&enemies[i], ppos, enemies[i].trans, moveamt);
}
#endif

#pragma auto_inline(on)
