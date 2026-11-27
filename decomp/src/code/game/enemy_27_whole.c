/* code\game\enemy.c, format_brain to gendir (0x3CF50-0x3D820): whole source
 * for enemy.27.c (format_brain), enemy.27b.c (init_enemy_vars, non-matching)
 * and enemy.27c.c (init_enemy, gendir). format_brain is a static with idx in
 * eax and gendir one with in in ecx and out in eax; statics.txt exports both
 * for the asm callers. SetEnemyObj takes e_ptr in esi and type in ebx
 * (enemy.26.c); the stand-in below only gives cl that convention, and objfix
 * drops it. enemy_fix_ai (0x3D820) is enemy.3e.c. */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/mb_node.h"
#include "shared/gauntworld.h"

extern float ene_height[34];         /* PDB; 0x11CC20 */
extern float ene_width[34];          /* PDB; 0x11CCA8 */
extern float ene_attn[34];           /* PDB; 0x11CD30 */
extern float ene_coll[34];           /* PDB; 0x11CDB8 */
extern float enemy_speed[34];        /* PDB; 0x11CE40 */
extern float enemy_fight[34];        /* PDB; 0x11CEC8, read only */
extern float lbl_0011CF50[34];       /* PDB enemy_armor (unnamed in symbols.txt); read only */
extern float enemy_health[34];       /* PDB; 0x11CFD8 */
extern int lbl_0011D308[34];         /* PDB enemy_logic_num: the default AI per type */
extern unsigned int enemy_damagetype[34];/* 0x135330 */
extern unsigned int enemy_armortype[34]; /* 0x1353B8 */
extern float lbl_00BD4B94;           /* the floor default height FloorPos takes */

int RandInt(int n);
int PlayersAverageLevel(void);
void GetObjWorldMat(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void UpdateObjWorldMat(struct OBJGRP *obj);
void UpdateObjOffsets(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
float FloorPos(float *pos, float defy, float rad, int nocol);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);

#if defined(_MSC_VER) && defined(_M_IX86)
void SfxDeleteParented(struct mbnode *node, int a, int b);
void AtreeDelete(struct atree *atree);
void MBRemoveNode(struct mbnode *node, int a);
extern void *lbl_00BDAF80[];
extern int lbl_00BDB1E0[];
void *AtreeListInit(void *list, char *desc, struct atree *atree, char *name, int flags);
/* Any defined cdecl name will do here: the stand-in is dropped. */
char *EnemyTypePrefix(int type, int n, int upper);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent, int flags);
static void SetEnemyObj(struct enemy *e, int type, int lvl)
{
    if (e->type == 0x1b)
        SfxDeleteParented(e->objgrp.node, 0, -1);
    if (e->atree.root)
        AtreeDelete(&e->atree);
    if (e->objgrp.node)
        MBRemoveNode(e->objgrp.node, 0);
    e->atree.root = 0;
    e->objgrp.node = 0;
    if (type == 0x1f)
        e->flooroffset = 3.0f;
    else if (lbl_00BDAF80[type])
        AtreeListInit(lbl_00BDAF80[type], EnemyTypePrefix(type, lvl, 0), &e->atree, 0, 0x800);
    if (!e->objgrp.node)
        e->objgrp.node = MBOX_NewObject(EnemyTypePrefix(type, lvl, 1), 0, 0, 0);
    if (e->shadow)
        MBRemoveNode(e->shadow, 0);
    if (lvl < 1)
        lvl = 1;
    e->shadow = (struct mbnode *)(lbl_00BDB1E0[type] + lvl);
}
#else
void SetEnemyObj(struct enemy *e_ptr, int type, int level);
#endif

GDL_STATIC void format_brain(int idx)
{
    struct enemy *e = &enemies[idx];

    e->view = 3.1590459f; /* 181 degrees */
    e->ai_flags = 0;
    switch (e->algorithm) {
    case 0:
    case 27:
        e->route = 1;
        e->collided = 0;
        break;
    case 3:
        e->route = 1;
        e->collided = 0;
        e->counter1 = 0;
        e->counter2 = -1;
        e->flag2 = 0;
        break;
    case 2:
    case 4:
        e->play = 0;
        /* fall through */
    case 5:
    case 6:
        e->ai_flags = 1;
        break;
    case 8:
        e->route = 0;
        e->collided = 0;
        e->stuck_count = 0;
        e->guard_mode = 0;
        e->guard_closest = -1;
        e->guard_dist = 100000.0f;
        break;
    case 9:
        e->daction = 0;
        e->ai_flags = 5;
        break;
    case 11:
        e->ai_flags = 7;
        break;
    case 12:
        e->dest[0] = 0;
        e->dest[1] = 0;
        e->dest[2] = 0;
        /* fall through */
    case 7:
    case 10:
    case 13:
    case 20:
        e->route = 0;
        e->collided = 0;
        e->stuck_count = 0;
        break;
    case 14:
        e->route = 0;
        e->collided = 0;
        e->stuck_count = 0;
        e->counter1 = 0;
        break;
    case 16:
    case 17:
    case 23:
    case 26:
        e->flag2 = RandInt(10);
        /* fall through */
    case 21:
    case 24:
        e->counter1 = 0;
        break;
    case 28:
    case 29:
    case 31:
        e->flag2 = RandInt(30);
        e->counter1 = 0;
        e->counter2 = 0;
        break;
    case 30:
        e->route = 1;
        e->collided = 0;
        e->counter1 = RandInt(60) + 60;
        break;
    }
    e->count = 0;
    e->dead_end = 0;
    e->plr_ms = -1;
    e->ms_idx = 0;
    e->max_msidx = 4;
    e->watchdog = 0;
    e->lv = PlayersAverageLevel();
    e->operation_speed = 8;
    e->operation_count = RandInt(8);
}

void init_enemy_vars(int idx, float health, int ai)
{
    struct level_data *ld = level_data;
    struct enemy *e = &enemies[idx];
    float fight;
    int type, lvl, i;

    e->skinfx.nframes = 0;
    e->next_enemy = -1;
    e->prev_enemy = -1;
    e->action = 0;
    e->attack_timer = 0;
    e->stun_timer = 0;
    e->prev_closest = -1;
    e->closest = -1;
    e->close_dist = 1.0f;
    e->actual_dist = 1.0f;
    e->sight = ld->ene_visrad * 30.0;
    e->area = 0;
    e->hht = ene_height[e->type] * 0.5;
    e->rad = ene_width[e->type];
    e->coll_pnum = -1;
    e->coll_enenum = -1;
    e->coll_ip = 0;
    e->floor_wobj = 0;
    e->count = 0;
    e->moved = 0;
    e->stopped = 0;
    e->attack_index = -1;
    e->attack_count = 0;
    e->attack_flag = 0;
    e->damage = 0;
    e->damagetype = 0;
    for (i = 0; i < 5; i++)
        e->fxhittime[i] = 0;
    e->idle_time = 1.0f;
    e->damagedir[0] = 0;
    e->damagedir[1] = 0;
    e->damagedir[2] = 0;
    e->pushed[0] = 0;
    e->pushed[1] = 0;
    e->pushed[2] = 0;
    e->pushang = 0;
    e->push_cnt = 0;
    e->generator = 0;
    e->anim_done = -1;
    e->idle_secs = 0;
    e->idle_frac = 0;
    e->damage_count = 0;

    if (health > 0.667 * (enemy_health[e->type] * ld->ene_health))
        lvl = 3;
    else if (health > enemy_health[e->type] * ld->ene_health * 0.333)
        lvl = 2;
    else if (health > 0)
        lvl = 1;
    else
        lvl = 0;
    e->org_lvl = lvl;

    e->mode2 = 0;
    e->mode1 = 0;
    e->flag2 = 0;
    e->flag1 = 0;
    e->counter2 = 0;
    e->counter1 = 0;
    e->recognized = 0;
    e->skip_itemcol = 0;
    e->prev_dir = -999.9f;
    e->zspd = 0;
    e->xspd = 0;
    e->visible = 1;
    e->visactive = 1;
    e->gotitem = 0;
    e->specialfx = -1;
    e->alpha = 0;

    if (ai == 1)
        e->algorithm = 0;
    else if (ai == 10)
        e->algorithm = 7;
    else if (ai >= 0 && ai <= 0x1f)
        e->algorithm = ai;
    else
        e->algorithm = (short)lbl_0011D308[e->type];
    e->old_ai = e->algorithm;
    e->prev_ai = e->algorithm;

    format_brain(idx);

    /* get_enemy_fight (0x3C9D0) inlined: the original compares health with
     * fcomp [mem], where cl 13.00.9466 loads it and uses fcompp, as for
     * get_enemy_fight itself (and the org_lvl tests above). */
    type = e->type;
    e->atts.invspeed = 1.0 / enemy_speed[type];
    fight = enemy_fight[type] * level_data->ene_damage;
    health = enemy_health[type] * level_data->ene_health;
    if (!(health * 0.667 < e->health) && type != 0x1e) {
        if (health * 0.333 < e->health)
            fight *= 0.667;
        else
            fight *= 0.333;
    }
    e->atts.fight = fight;
    e->atts.armor = lbl_0011CF50[type];
    e->atts.damagetype = enemy_damagetype[type];
    e->atts.armortype = enemy_armortype[type];
}

void init_enemy(int idx, float *pos, int type, int level, int ai)
{
    struct enemy *e = &enemies[idx];
    float health;

    e->type = type;
    e->attn_offset[0] = 0;
    e->attn_offset[1] = ene_attn[type];
    e->attn_offset[2] = 0;
    e->coll_offset[0] = 0;
    e->coll_offset[1] = ene_coll[type];
    e->coll_offset[2] = 0;
    e->pyr[0] = 0;
    e->pyr[1] = 0;
    e->pyr[2] = 0;
    e->state = 1;
    e->endurance = 0;
    SetEnemyObj(e, type, level);
    if (level > 3)
        level = 2;
    if (ai == 0x12)
        level = 1;
    health = enemy_health[type];
    if (type != 0x1e)
        health *= level_data->ene_health;
    if (type < 0x1c)
        health = level * (health * 0.333);
    GetObjWorldMat(&e->objgrp, e->coll_offset, e->attn_offset);
    if (e->objgrp.node) {
        e->objgrp.worldmat[3][0] = pos[0];
        e->objgrp.worldmat[3][1] = pos[1];
        e->objgrp.worldmat[3][2] = pos[2];
        e->objgrp.worldmat[3][1] = FloorPos(pos, lbl_00BD4B94, 0.1f, 2);
        MBTreeClearFlags(e->objgrp.node, 2, 0);
        e->health = health;
        init_enemy_vars(idx, health, ai);
        if (type == 0x1e)
            e->org_lvl = (short)level;
        e->objgrp.worldmat[3][1] += e->flooroffset;
    }
    UpdateObjWorldMat(&e->objgrp);
    UpdateObjOffsets(&e->objgrp, e->coll_offset, e->attn_offset);
    e->floory = e->objgrp.worldmat[3][1];
    if (e->shadow) {
        e->shadow->mat[3][0] = e->objgrp.node->mat[3][0];
        e->shadow->mat[3][1] = e->objgrp.node->mat[3][1];
        e->shadow->mat[3][2] = e->objgrp.node->mat[3][2];
    }
    if (e->atree.root)
        AnimateATree(&e->atree, 0, 2);
}

GDL_STATIC float gendir(int j, float *in, float *out)
{
    float x = in[0];
    float z = in[2];

    out[1] = in[1];
    switch (j) {
    case 1:
        out[0] = -x;
        out[2] = -z;
        return 3.14159274f;
    case 2:
        out[0] = -z;
        out[2] = x;
        return -1.57079637f;
    case 3:
        out[0] = z;
        out[2] = -x;
        return 1.57079637f;
    case 4:
        out[0] = x * 0.707 + z * 0.707;
        out[2] = z * 0.707 - x * 0.707;
        return 0.785398185f;
    case 5:
        out[0] = x * 0.707 - z * 0.707;
        out[2] = x * 0.707 + z * 0.707;
        return -0.785398185f;
    case 6:
        out[0] = z * 0.707 - x * 0.707;
        out[2] = -x * 0.707 - z * 0.707;
        return 2.3561945f;
    case 7:
        out[0] = -x * 0.707 - z * 0.707;
        out[2] = x * 0.707 - z * 0.707;
        return -2.3561945f;
    }
    out[0] = x;
    out[2] = z;
    return 0.0f;
}

/* Stand-in caller, so cl keeps gendir with its register arguments; objfix
 * drops it. */
#if defined(_MSC_VER) && defined(_M_IX86)
float generate_enemy(int j, float *dpos, float *p2)
{
    return gendir(j, dpos, p2);
}
#endif
