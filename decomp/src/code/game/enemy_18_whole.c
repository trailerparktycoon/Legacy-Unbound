/* code\game\enemy.c, shoot_missile and enemy_attack_control (0x3E5B0-0x3EA40)
 * and do_enemies (0x45B30-0x46350): whole source for enemy.4b.c and
 * enemy.18.c. cc.py drops the functions outside each unit's range.
 * shoot_missile and enemy_attack_control are register-argument statics
 * (statics.txt exports enemy_attack_control). The statics between them and
 * do_enemies are copies of the C in enemy.19.c, enemy_5_whole.c,
 * enemy_6_whole.c and enemy.37.c, written only so cl gives do_enemies'
 * calls the original's register arguments; cc.py drops them, and 64-bit
 * builds declare them instead. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/player.h"
#include "shared/mb_node.h"
#include "shared/gauntworld.h"
#include <math.h>
#include "game/enemy.h"

#pragma auto_inline(off)

#define PI 3.141592654
#define FIXANG(a) ((a) > PI ? (a) - 2 * PI : (a) <= -PI ? (a) + 2 * PI : (a))

extern unsigned int vb_elapsed;
extern float SPF;
extern int BossIndex;
extern int help;
extern int paused;
extern int cam_wait;
extern int lbl_00BD4CF0;
extern int lbl_00BD4C40;
extern int lbl_00134218;
extern int lbl_00BDA700;
extern float EnemyShrink;
extern float FWRDVAL[0x2D];
extern float enemy_speed[34];
extern float enemy_fight[34];
extern int death_touch;
extern int did_action;
extern char lbl_00BEC0A0[];
extern char lbl_0011D634[];


void ProcessCritterList(void);
int DoEnemyAction(struct enemy *e);
void set_suicide_bomber_index(void);
int MBWorldSphereVisible(float *center_w, float radius);
void GetObjWorldMat(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void UpdateObjWorldMat(struct OBJGRP *obj);
int do_enemy_collide(int i, float moveamt);
void do_enemy_move(int ii);
int ProcessSkinFX(struct skinfx *fx, struct mbnode *mb, void *n);
int DeleteEffect(int idx, int force);
void NewHelp(int num, int pnum, float *pos);
void kill_enemy(int ii);
int MBTreeGetAlpha(struct mbnode *node);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
int RandInt(int n);
void AudioSuchBravery(int plyr);
void AudioHeroicEffort(int plyr);
void AudioEnemyShootArrow(float *pos);
void AudioDemonFireBall(float *pos);
void AudioEnemyShootFireball(float *pos);
void AudioEnemyBite(struct enemy *e);
void AudioPlayerHit(int plyr, int hit);
void kill_death_sound(void);
int sprintf(char *buf, const char *fmt, ...);
#include "game/fontmsg.h"
int EnemyStartMissile(struct enemy *ep, float *target, float *startpos, int mtype);
int damage_enemy(struct enemy *e_ptr, float damage, int player, int type,
                 float *hitpos, float *damagedir, int audio);
int damage_player(int pnum, float damage, int show, unsigned int flags, float *dir);
void heal_player(struct player *pp, float amt);
void StartGemFX(float *pos, int n);
float NormalVector(float *v);

static void shoot_missile(struct enemy *e, float *to, float *from)
{
    int type;

    if (e->algorithm == 0x1c || e->algorithm == 0x1d)
        type = 2;
    else if (e->algorithm == 0x10 || e->algorithm == 0x17)
        type = 0;
    else if (e->algorithm == 0x11 || e->algorithm == 0x1a)
        type = 1;
    else
        type = 2;
    if (!EnemyStartMissile(e, to, from, type))
        return;
    if (type == 0)
        AudioEnemyShootArrow(from);
    else if (type == 2) {
        if (e->type == 2)
            AudioDemonFireBall(from);
        else
            AudioEnemyShootFireball(from);
    }
}

GDL_STATIC void enemy_attack_control(struct enemy *e)
{
    float damage;
    float pos[3];
    float dir[3];
    int sndflg;
    unsigned int flags = 0;
    struct player *p;

    if (((e->algorithm == 0x1c || e->algorithm == 0x1d || e->algorithm == 0x1e) &&
         (e->attack_flag & 0xf)) ||
        (e->algorithm == 0x1f && (e->attack_flag & 2))) {
        if (e->coll_pnum < 0) {
            if (e->closest >= 0) {
                pos[0] = players[e->closest].objgrp.coll_pos[0];
                pos[1] = players[e->closest].objgrp.coll_pos[1];
                pos[2] = players[e->closest].objgrp.coll_pos[2];
            } else {
                pos[0] = e->objgrp.coll_pos[0];
                pos[1] = e->objgrp.coll_pos[1];
                pos[2] = e->objgrp.coll_pos[2];
                pos[0] += sin(e->pyr[1]) * 20.0;
                pos[2] += cos(e->pyr[1]) * 20.0;
            }
            shoot_missile(e, pos, e->objgrp.coll_pos);
            e->attack_flag &= ~0xf;
        }
    }
    if (e->attack_index >= 0 && (e->attack_flag & 0xf)) {
        p = &players[e->attack_index];
        if (p->state == 1) {
            damage = e->atts.fight;
            sndflg = 1;
            if (EnemyShrink < 1.0) {
                flags = 0x40000000;
                damage *= 0.5;
            } else {
                if (e->attack_flag & 2) {
                    damage *= 1.5;
                    if (e->hht > 2.0)
                        flags = 0x10;
                }
                if (e->type == 0x1d)
                    flags |= 0x20;
                if (e->hht <= 2.0)
                    flags |= 0x40000000;
            }
            if (p->health_vamp_flag) {
                float kbdir[3];

                kbdir[0] = e->objgrp.coll_pos[0];
                kbdir[1] = e->objgrp.coll_pos[1];
                kbdir[2] = e->objgrp.coll_pos[2];
                p->objgrp.coll_pos[0] = 0;
                p->objgrp.coll_pos[1] = 0;
                p->objgrp.coll_pos[2] = 0;
                damage_enemy(e, damage, -1, 0x200, p->objgrp.coll_pos, kbdir, 1);
                heal_player(p, damage);
                damage = 0;
                flags = 0x40000000;
                StartGemFX(p->objgrp.attn_pos, 1);
            } else if (p->hand_of_death_flag) {
                float kbdir[3];

                kbdir[0] = e->objgrp.coll_pos[0];
                kbdir[1] = e->objgrp.coll_pos[1];
                kbdir[2] = e->objgrp.coll_pos[2];
                p->objgrp.coll_pos[0] = 0;
                p->objgrp.coll_pos[1] = 0;
                p->objgrp.coll_pos[2] = 0;
                damage_enemy(e, damage, -1, 0, p->objgrp.coll_pos, kbdir, 1);
                damage = 0;
                flags = 0x40000000;
                StartGemFX(p->objgrp.attn_pos, 1);
            }
            if ((e->hht <= 2.0 && e->type != 0x1f) || e->type == 2 || e->type == 8 ||
                e->type == 0xb) {
                AudioEnemyBite(e);
                sndflg = 0;
            } else if (e->type == 5 || e->type == 4 || e->type == 0xa) {
                AudioPlayerHit(e->attack_index, (e->org_lvl < 2) + 3);
                sndflg = 0;
            }
            if (flags & 0x130) {
                dir[0] = p->objgrp.coll_pos[0] - e->objgrp.coll_pos[0];
                dir[1] = p->objgrp.coll_pos[1] - e->objgrp.coll_pos[1];
                dir[2] = p->objgrp.coll_pos[2] - e->objgrp.coll_pos[2];
                dir[1] = -dir[1];
                NormalVector(dir);
                damage_player(e->attack_index, damage, sndflg, flags, dir);
            } else
                damage_player(e->attack_index, damage, sndflg, flags, 0);
            did_action = 1;
            e->attack_count++;
            e->attack_flag &= ~0xf;
        }
        e->attack_index = -1;
    }
    if (e->attack_flag & 0x10) {
        if (e->closest >= 0) {
            pos[0] = players[e->closest].objgrp.coll_pos[0];
            pos[1] = players[e->closest].objgrp.coll_pos[1];
            pos[2] = players[e->closest].objgrp.coll_pos[2];
        } else {
            pos[0] = e->objgrp.coll_pos[0];
            pos[1] = e->objgrp.coll_pos[1];
            pos[2] = e->objgrp.coll_pos[2];
            pos[0] += sin(e->pyr[1]) * 20.0;
            pos[2] += cos(e->pyr[1]) * 20.0;
        }
        shoot_missile(e, pos, e->objgrp.coll_pos);
        e->flag1 = 1;
        e->attack_flag &= ~0x10;
    }
}

/* Stand-ins (copies of the C in the units named above). */
#ifdef _MSC_VER
extern int It;
extern int frame_main;
extern int lbl_00BAE834;
extern int BossIsDying;
extern float lbl_0011D390[];
float get_yaw(float *a, float *b);
void RequestEnemyAction(struct enemy *e, int action);
void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate, int repeat);
void AddEnemyHitCol(float *pos, struct OBJGRP *grp, int a, int b, int type, float hht);
int do_ai(int ii);

#define EDIST(p, e, d)                                                       \
    do {                                                                     \
        float dx_, dy_, dz_;                                                 \
        if ((p)->mikey_dropped_flag > 2) {                                   \
            dx_ = (e)->objgrp.coll_pos[0] - (p)->mikey_objgrp.coll_pos[0];   \
            dy_ = (e)->objgrp.coll_pos[1] - (p)->mikey_objgrp.coll_pos[1];   \
            dz_ = (e)->objgrp.coll_pos[2] - (p)->mikey_objgrp.coll_pos[2];   \
        } else {                                                             \
            dx_ = (e)->objgrp.coll_pos[0] - (p)->objgrp.coll_pos[0];         \
            dy_ = (e)->objgrp.coll_pos[1] - (p)->objgrp.coll_pos[1];         \
            dz_ = (e)->objgrp.coll_pos[2] - (p)->objgrp.coll_pos[2];         \
        }                                                                    \
        (d) = (float)sqrt(dx_ * dx_ + dy_ * dy_ + dz_ * dz_);                \
    } while (0)

static float calc_enemy_to_player_distance(struct player *p,
                                               struct enemy *e)
{
    float d;

    EDIST(p, e, d);
    return d;
}

static void find_closest_player(int i)
{
    struct enemy *e = &enemies[i];
    float mindist = 100000.0f;
    float dist, d2;
    struct player *p;
    int n, recheck;

    for (n = 0, p = players; n < 4; n++, p++) {
        if (p->state == 1)
            break;
    }
    if (n >= 4)
        e->recognized = 0;
    if (It >= 0 && players[It].state == 1 &&
        !(players[It].atts.special & 4) &&
        !(e->type == 0x1e && (players[It].atts.armortype & 0x80000))) {
        e->prev_closest = e->closest;
        e->closest = It;
        e->actual_dist = calc_enemy_to_player_distance(&players[It], e);
        e->close_dist = e->actual_dist + players[It].dist_offset;
    } else {
        if (((frame_main ^ i) & 7) && e->closest >= 0)
            recheck = 0;
        else
            recheck = 1;
        if ((e->closest < 0 || players[e->closest].state == 1) && !recheck) {
        } else {
            e->actual_dist = e->close_dist = 100000.0f;
            e->prev_closest = e->closest;
            e->closest = -1;
            if (e->type == 0x1e)
                e->counter2 = -1;
            for (; n < 4; n++, p++) {
                if (p->state != 1 || (p->atts.special & 4))
                    continue;
                EDIST(p, e, dist);
                d2 = dist;
                if (dist > e->sight)
                    continue;
                if (e->type == 0x1e && (p->atts.armortype & 0x80000)) {
                    if (dist < mindist) {
                        mindist = dist;
                        e->counter2 = n;
                    }
                    continue;
                }
                if (dist > e->rad * 5.0)
                    d2 = dist + p->dist_offset;
                if (d2 < e->close_dist) {
                    if (e->view < PI &&
                        fabs(get_yaw(p->objgrp.coll_pos, e->objgrp.coll_pos) -
                             e->pyr[1]) > e->view) {
                    } else {
                        e->close_dist = d2;
                        e->actual_dist = dist;
                        e->closest = n;
                    }
                }
            }
        }
    }
    if (e->closest >= 0) {
        if (e->actual_dist <= e->sight) {
            players[e->closest].num_approaching++;
            e->recognized = 1;
            players[e->closest].dist_offset += 2.0;
        }
    } else {
        e->actual_dist = 100000.0f;
        e->close_dist = 100000.0f;
    }
}

static void enemy_knockback_control(struct enemy *e)
{
    float f;
    float px, py, pz;

    if (e->type == lbl_00BED088)
        return;
    if (e->damage >= 1.0) {
        if ((e->damagetype & 0x10160) ||
            (e->damage > 10.0f && (e->damagetype & 0x200))) {
            RequestEnemyAction(e, 0x1d);
            if (e->type == 0x1d)
                e->flag1 = 1;
            if (e->type == 0x15)
                f = 0.0f;
            else if (e->hht <= 2.0 && e->type != 0x1f)
                f = 40.0f;
            else if (e->type == 0x1d)
                f = 2.0f;
            else
                f = 20.0f;
            e->pushed[0] += f * e->damagedir[0];
            e->pushed[1] += f * e->damagedir[1];
            e->pushed[2] += f * e->damagedir[2];
        } else if (e->damagetype & 0x10) {
            if (e->type == 0x1d || e->type == 0x15)
                goto flag;
            RequestEnemyAction(e, 0x1c);
            e->pushed[0] += e->damagedir[0] * 8.0f;
            e->pushed[1] += e->damagedir[1] * 8.0f;
            e->pushed[2] += e->damagedir[2] * 8.0f;
        } else {
            if (e->type != 0x1d) {
                RequestEnemyAction(e, 0x1c);
                goto clamp;
            }
        flag:
            e->flag1 = 1;
            goto clamp;
        }
        e->pushang = atan2(e->damagedir[0], e->damagedir[2]) + PI;
        e->pushang = FIXANG(e->pushang);
        e->damagedir[0] = 0;
        e->damagedir[1] = 0;
        e->damagedir[2] = 0;
    clamp:
        pz = e->pushed[2];
        py = e->pushed[1];
        px = e->pushed[0];
        if (px * px + py * py + pz * pz > 1600.0) {
            NormalVector(e->pushed);
            e->pushed[0] *= 40.0;
            e->pushed[1] *= 40.0;
            e->pushed[2] *= 40.0;
        }
        e->damage = 0;
        e->damagetype = 0;
        if (e->health <= 0.0f)
            RequestEnemyAction(e, 0x20);
        else
            SetSkinFX(&e->skinfx, lbl_00BAE834, 1, 1.0f, 1);
    }
    pz = e->pushed[2];
    px = e->pushed[0];
    e->pushmag2 = px * px + pz * pz;
}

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

static float turn_enemy_ang(struct enemy *e, float desty)
{
    float maxdy;
    float angle;
    float diff;
    int done = 0;
    int dir;

    if (e->action >= 0x1c)
        return e->pyr[1];
    angle = e->pyr[1];
    maxdy = lbl_0011D390[e->type];
    if (e->action != 1) {
        if (e->action == 4 || e->action == 0x1d)
            maxdy *= 3.0;
        diff = desty - angle;
        diff = FIXANG(diff);
        maxdy *= (float)vb_elapsed;
        if (diff >= 0.0f) {
            if (diff <= maxdy)
                done = 1;
            dir = 1;
        } else {
            if (diff >= -maxdy)
                done = 1;
            dir = -1;
        }
        if (done)
            angle = desty;
        else if (dir > 0)
            angle += maxdy;
        else
            angle -= maxdy;
        angle = FIXANG(angle);
    }
    return angle;
}

static int enemy_ai_control(int ii)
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

#else
void find_closest_player(int i);
void enemy_knockback_control(struct enemy *e);
int enemy_ai_control(int ii);
float turn_enemy_ang(struct enemy *e, float desty);
#endif

void do_enemies(void)
{
    float rad;
    int cnt = 0;
    int i;
    struct enemy *e;
    struct player *p;
    float spd;

    ProcessCritterList();
    if (BossIndex >= 0)
        enemies[BossIndex].state = 1;
    if (paused | help)
        return;
    if (cam_wait) {
        if (lbl_00BD4CF0) {
            for (i = 0; i < NumEnemies; i++) {
                e = &enemies[i];
                if (e->state == 1 && e->type != BossType) {
                    if (e->type == 0x1d)
                        e->daction = 1;
                    else
                        e->daction = e->type ? 0 : 3;
                    if (e->atree.root)
                        e->action = DoEnemyAction(e);
                }
            }
        }
        return;
    }
    p = players;
    for (i = 0; i < 4; i++, p++) {
        if (p->state == 1) {
            p->num_approaching = 0;
            p->dist_offset = 0;
        }
    }
    death_touch = 0;
    spd = vb_elapsed * level_data->ene_speed;
    for (i = 0; i < 0x2D; i++)
#if defined(_MSC_VER) && defined(_M_IX86)
        FWRDVAL[i] = spd * enemy_speed[i];
#else
        /* The original reads 45 entries, running into enemy_fight. */
        FWRDVAL[i] = spd * (i < 34 ? enemy_speed[i] : enemy_fight[i - 34]);
#endif
    set_suicide_bomber_index();
    lbl_00BDA700 = 0;
    for (i = 0; i < NumEnemies; i++) {
        e = &enemies[i];
        if (e->state) {
            rad = e->rad + e->rad;
            e->visible = MBWorldSphereVisible(e->objgrp.attn_pos, rad);
            e->visactive = MBWorldSphereVisible(e->objgrp.attn_pos, rad + 15.0);
            if (e->visible)
                lbl_00BDA700++;
        }
    }
    for (i = 0; i < NumEnemies; i++) {
        e = &enemies[i];
        e->old_ai = e->algorithm;
        e->operation_count += vb_elapsed;
        if (e->idle_secs > 0.0f)
            e->idle_secs -= SPF;
        if (!e->type)
            e->daction = 3;
        else
            e->daction = 0;
        switch (e->state) {
        case 1:
        case 7:
            cnt++;
            if (e->type == BossType)
                break;
            GetObjWorldMat(&e->objgrp, e->coll_offset, e->attn_offset);
            if (lbl_00BD4C40) {
                e->atree.animinfo.starttime += SPF;
                enemy_knockback_control(e);
                do_enemy_collide(i, 0);
            } else if (lbl_00134218) {
                e->daction = 0;
                e->action = DoEnemyAction(e);
                do_enemy_collide(i, 0);
                enemy_knockback_control(e);
            } else {
                find_closest_player(i);
                enemy_attack_control(e);
                enemy_knockback_control(e);
                if (enemy_ai_control(i))
                    break;
                if (e->atree.root)
                    e->action = DoEnemyAction(e);
                e->anim_done = e->action == e->daction ? -1 : 0;
            }
            ProcessSkinFX(&e->skinfx, e->objgrp.node, 0);
            UpdateObjWorldMat(&e->objgrp);
            break;
        case 6:
            GetObjWorldMat(&e->objgrp, e->coll_offset, e->attn_offset);
            cnt++;
            break;
        case 8:
            GetObjWorldMat(&e->objgrp, e->coll_offset, e->attn_offset);
            cnt++;
            if (e->type == BossType)
                goto shadow;
            if (e->type == 0x1e) {
                int alpha = e->alpha;

                if (e->specialfx >= 0)
                    e->specialfx = DeleteEffect(e->specialfx, 1);
                if (alpha >= 0xff) {
                    if (e->flag2) {
                        if (e->org_lvl == 2)
                            NewHelp(0x81, e->coll_pnum, e->objgrp.attn_pos);
                        else
                            NewHelp(0x83, e->coll_pnum, e->objgrp.attn_pos);
                    }
                    kill_enemy(i);
                } else {
                    MBTreeSetAlpha(e->objgrp.node, alpha, 1);
                    e->objgrp.worldmat[3][1] += SPF * 10.0;
                    e->alpha += vb_elapsed * 4;
                    UpdateObjWorldMat(&e->objgrp);
                    goto shadow;
                }
                break;
            }
            enemy_knockback_control(e);
            e->daction = 0x20;
            e->pyr[1] = turn_enemy_ang(e, e->ang);
            do_enemy_move(i);
            if (e->atree.root) {
                if (e->type != BossType)
                    e->action = DoEnemyAction(e);
                e->anim_done = e->action == e->daction ? -1 : 0;
            }
            ProcessSkinFX(&e->skinfx, e->objgrp.node, 0);
            if ((e->action != 0x1c && e->action != 0x1d && e->action != 0x20) ||
                e->skinfx.nframes <= 0.0f) {
                if (e->type == 0x1d) {
                    if (!RandInt(2))
                        AudioSuchBravery(e->area);
                    else
                        AudioHeroicEffort(e->area);
                }
                kill_enemy(i);
                break;
            }
            UpdateObjWorldMat(&e->objgrp);
        shadow:
            if (e->shadow) {
                e->shadow->mat[3][0] = e->objgrp.worldmat[3][0];
                e->shadow->mat[3][1] = e->objgrp.worldmat[3][1];
                e->shadow->mat[3][2] = e->objgrp.worldmat[3][2];
            }
            break;
        }
        e->prev_ai = e->algorithm;
        e->algorithm = e->old_ai;
        if (e->operation_count >= e->operation_speed)
            e->operation_count -= e->operation_speed;
        e->pushed[0] *= 0.8;
        e->pushed[1] *= 0.8;
        e->pushed[2] *= 0.8;
        if (fabs(e->pushed[0]) < 0.01)
            e->pushed[0] = 0;
        if (fabs(e->pushed[1]) < 0.01)
            e->pushed[1] = 0;
        if (fabs(e->pushed[2]) < 0.01)
            e->pushed[2] = 0;
        if (e->pushed[1] > 0.0f) {
            e->pushed[1] -= SPF * 100.0f;
            if (e->pushed[1] < 0.0f)
                e->pushed[1] = 0;
        }
        if (BossType < 0) {
            if (EnemyShrink != 1.0) {
                if (e->objgrp.node) {
                    MBTreeSetFlags(e->objgrp.node, 8, 0);
                    e->objgrp.node->scale[0] = EnemyShrink;
                    e->objgrp.node->scale[1] = EnemyShrink;
                    e->objgrp.node->scale[2] = EnemyShrink;
                }
                if (e->shadow) {
                    MBTreeSetFlags(e->shadow, 8, 0);
                    e->shadow->scale[0] = EnemyShrink;
                    e->shadow->scale[1] = EnemyShrink;
                    e->shadow->scale[2] = EnemyShrink;
                }
            } else {
                if (e->objgrp.node) {
                    MBTreeClearFlags(e->objgrp.node, 8, 0);
                    e->objgrp.node->scale[0] = 1.0f;
                    e->objgrp.node->scale[1] = 1.0f;
                    e->objgrp.node->scale[2] = 1.0f;
                }
                if (e->shadow) {
                    MBTreeClearFlags(e->shadow, 8, 0);
                    e->shadow->scale[0] = 1.0f;
                    e->shadow->scale[1] = 1.0f;
                    e->shadow->scale[2] = 1.0f;
                }
            }
        }
    }
    if (!death_touch)
        kill_death_sound();
    if ((AuxLevels & 0x10) && (AuxLevels & 1)) {
        sprintf(lbl_00BEC0A0, lbl_0011D634, cnt);
        *(unsigned int *)DrawTextScaled(-256, 0x144, 0, 0xff0000, 1.2f, lbl_00BEC0A0) |= 0x40000;
    }
}
