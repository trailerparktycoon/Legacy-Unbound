/* code\game\enemy.c, continued: 0x45990-0x45B30 (enemy_ai_control).
 * enemy_ai_control is a register-argument static (statics.txt exports it);
 * the enemy_mod_alpha stand-in before it only gives cl the original's
 * convention (the real one is in enemy_5_whole.c), and objfix drops it. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "game/enemy.h"

#pragma auto_inline(off)

int do_ai(int ii);
int RandInt(int n);
void kill_enemy(int num);
void AddEnemyHitCol(float *pos, struct OBJGRP *grp, int a, int b, int type, float hht);
int MBTreeGetAlpha(struct mbnode *node);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);

extern unsigned int vb_elapsed;
extern int lbl_00BED088;
extern int BossIsDying;

#ifdef _MSC_VER
static void enemy_mod_alpha(struct enemy *e, int delta)
{
    int alpha = MBTreeGetAlpha(e->objgrp.node);

    if ((delta > 0 && alpha >= 255) || (delta < 0 && alpha == 0))
        return;
    alpha += vb_elapsed * delta;
    if (alpha < 0)
        alpha = 0;
    else if (alpha > 255)
        alpha = 255;
    if (alpha == 255) {
        MBTreeSetFlags(e->objgrp.node, 2, 0);
        MBTreeSetFlags(e->shadow, 2, 0);
    } else {
        MBTreeSetAlpha(e->objgrp.node, alpha, 1);
        MBTreeSetAlpha(e->shadow, alpha, 1);
        MBTreeClearFlags(e->objgrp.node, 2, 0);
        MBTreeClearFlags(e->shadow, 2, 0);
    }
}
#else
void enemy_mod_alpha(struct enemy *e, int delta);
#endif

GDL_STATIC int enemy_ai_control(int ii)
{
    struct enemy *e = &enemies[ii];
    int ret;
    int action;

    e->watchdog += vb_elapsed;
    if (e->actual_dist > e->sight &&e->visactive == 0)
        return -1;
    if (e->prev_closest >= 0 && e->closest != e->prev_closest) {
        e->ms_idx = 0;
        e->max_msidx = 4;
    }
    if (lbl_00BED088 >= 0 && BossIsDying) {
        AddEnemyHitCol(e->objgrp.attn_pos,&e->objgrp, 0, 1, e->type, e->hht);
        kill_enemy(ii);
        return -1;
    }
    ret = do_ai(ii);
    action = e->action;
    if (action == 1)
        e->daction = 3;
    if (e->type == 0x18) {
        if (action == 3 || action == 4 || action == 0) {
            if (e->endurance == 0) {
                enemy_mod_alpha(e, -16);
                e->endurance = RandInt(60) + 60;
            } else if (e->endurance > 0) {
                enemy_mod_alpha(e, -16);
                e->endurance -= vb_elapsed;
                if (e->endurance < 0)
                    e->endurance = -60 - RandInt(60);
            } else {
                enemy_mod_alpha(e, 16);
                e->endurance += vb_elapsed;
                if (e->endurance > 0)
                    e->endurance = 0;
            }
        } else {
            enemy_mod_alpha(e, -16);
            e->endurance = 0;
        }
    }
    return ret;
}

/* Stand-in caller (under another function's name, so cc.py drops it) so cl
 * keeps the static. */
#ifdef _MSC_VER
void enemy_update(void)
{
    enemy_ai_control(0);
}
#endif

#pragma auto_inline(on)
