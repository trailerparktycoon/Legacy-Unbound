/* code\game\enemy.c, continued: 0x3F9B0-0x3FB70 (EnemyCollideEnemy), in
 * nonmatching.txt: the original keeps idx * 0x394 in edi and the grid index
 * in ebx, cl swaps the two (and schedules the o = &enemies[i] lea before the
 * idx test); the logic, frame, block layout and size match. enemy.7b.c compiles this
 * file for do_enemy_attack, which matches.
 *
 * enemy.28.c comes first so do_enemy_attack calls the register-argument
 * enemy_dies (ep in ecx) as the original does; cc.py drops its functions.
 * Both statics are exported through statics.txt for the asm callers. */
#include "enemy.28.c"
#include "game/critter.h"

#pragma auto_inline(off)

extern unsigned int vb_elapsed;
extern int did_action;
extern int death_touch;
extern int It;

int LineCylinderCollide(float *ppos, float *startp, float *endp, float *resp,
                        float rad, float hheight, int flag);
float NormalVector2D(float *v);
void CritterCollideStart(float *pt, float rad, struct crit_inst *skip);
struct crit_inst *CritterLineCollide(float *startp, float *endp, float *resp,
                                     float tgtrad, int fxid, float dtime, int flag);
void StartEnemyGrid(float *pos, float rad);
int NextGridEnemy(void);
void RequestEnemyAction(struct enemy *e, int action);
void AddExp(int player, int xp, int close);
int damage_player(int pnum, float damage, int show, unsigned int flags, float *dir);
void NewHelp(int num, int pnum, float *pos);
int StartDeathFX(struct mbnode *node, int lvl, int flag);
void do_death_sound(float *pos, int pnum);
void AudioDeathLaugh(float *pos);

GDL_STATIC int EnemyCollideEnemy(int idx, float *ppos, float *npos, float *colp,
                                 float erad, float ehheight, int *slide)
{
    int i, n;
    int ce;
    float dist;
    float mindist;
    float tvec[3];
    float tcolp[3];
    int res;
    int first;
    struct enemy *o;
    struct crit_inst *cr;

    ce = enemies[idx].coll_enenum;
    mindist = 100000.0f;
    res = -1;
    first = -1;
    if (!slide && ce < 0x10000)
        first = ce;
    CritterCollideStart(npos, erad, 0);
    cr = CritterLineCollide(ppos, npos, tcolp, erad, -1, 0, 2);
    if (cr)
        return cr->index | 0x10000;
    StartEnemyGrid(npos, erad);
    for (;;) {
        if (first < 0) {
            i = NextGridEnemy();
        } else {
            i = first;
            first = -1;
        }
        if (i < 0)
            break;
        o = &enemies[i];
        if (i == idx)
            continue;
        if (!o->state || o->state == 8)
            continue;
        for (n = enemies[idx].next_enemy; n >= 0; n = enemies[n].next_enemy) {
            if (n == i)
                goto next;
        }
        if (o->hht <= 2.0 && o->type == 0x1d)
            continue;
        tvec[0] = o->objgrp.coll_pos[0] - npos[0];
        tvec[1] = o->objgrp.coll_pos[1] - npos[1];
        tvec[2] = o->objgrp.coll_pos[2] - npos[2];
        dist = NormalVector2D(tvec);
        if (!(dist >= mindist)) {
            if (LineCylinderCollide(o->objgrp.coll_pos, ppos, npos, tcolp,
                                    erad + o->rad, ehheight + o->hht, 1)) {
                mindist = dist;
                res = i;
                if (!slide && i == ce)
                    break;
            }
        }
    next:;
    }
    return res;
}

GDL_STATIC void do_enemy_attack(int i)
{
    struct enemy *e = &enemies[i];
    int res;

    if (e->type == 0x1e) {
        if (e->stun_timer > 0)
            return;
        if (players[e->coll_pnum].atts.armortype & 0x80000)
            return;
        if (e->endurance > 0) {
            e->endurance--;
            return;
        }
        RequestEnemyAction(e, 0xc);
        e->attack_timer -= vb_elapsed;
        if (e->attack_timer > 0)
            return;
        e->attack_timer += 3;
        if (e->org_lvl == 2) {
            AddExp(e->coll_pnum, -1, -2);
            res = 0;
        } else {
            res = damage_player(e->coll_pnum, -e->atts.fight, 1, 0x1000, 0);
        }
        if (e->org_lvl == 2)
            NewHelp(0x80, e->coll_pnum, e->objgrp.attn_pos);
        else
            NewHelp(0x82, e->coll_pnum, e->objgrp.attn_pos);
        e->attack_count++;
        did_action = 1;
        if (res)
            e->health = 0;
        else if (e->specialfx < 0)
            e->specialfx = StartDeathFX(e->objgrp.node, e->org_lvl, 0);
        {
            float f = e->atts.fight;

            e->health -= f;
        }
        if (e->health >= 0.0) {
            do_death_sound(e->objgrp.worldmat[3], e->coll_pnum);
            death_touch = 1;
        } else {
            e->flag2 = 1;
            AudioDeathLaugh(e->objgrp.worldmat[3]);
            enemy_dies(e, e->coll_pnum);
        }
    } else if (e->type == 0x1f) {
        if (It >= 0)
            players[It].is_it = 0;
        It = e->coll_pnum;
        players[It].is_it = 1;
        NewHelp(0x32, players[It].index, players[It].objgrp.attn_pos);
        enemy_dies(e, It);
    } else if (e->algorithm != 0x1f) {
        e->attack_index = e->coll_pnum;
        if ((e->attack_count & 7) == 7)
            RequestEnemyAction(e, 0x10);
        else
            RequestEnemyAction(e, 0xc);
    }
}

/* Stand-in caller, so cl keeps the statics; objfix drops it. */
#ifdef _MSC_VER
int do_ai(int ii)
{
    float p[3];

    do_enemy_attack(ii);
    return EnemyCollideEnemy(ii, p, p, 0, 1.0f, 1.0f, 0);
}
#endif
