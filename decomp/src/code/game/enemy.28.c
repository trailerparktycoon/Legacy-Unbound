/* code\game\enemy.c, continued: 0x3D990-0x3DD70 (uncouple_enemy to
 * kill_enemy). uncouple_enemy, enemy_dies and enemy_death_fx are statics
 * with register arguments; statics.txt exports them for the asm callers.
 * damage_enemy at the end is enemy.28b.c's (non-matching). */
#include "shared/gdl_static.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include "shared/player.h"
#include "shared/gauntworld.h"
#include "shared/gamedefs.h"
#include "game/enemy.h"

#pragma auto_inline(off)

/* The generator item's per-type bytes (the PDB union is not mapped). */
#define IB(ip, off) (*((signed char *)(ip) + (off)))

extern int lbl_00134218;
extern int lbl_00BDB1C0;
extern int enemy_delete_ok;
extern char lbl_0011D608[];
extern char lbl_0011D62C[];

int sprintf(char *buf, const char *fmt, ...);
int toupper(int c);
char *LevelEnemyDesc(int type);
struct item *AddItem(int type, int subtype, char *desc, float (*mat)[4]);
void PlaceItem(struct item *item);
int StartBagFX(float *pos, float speed, int owner);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void AtreeDelete(struct atree *atree);
void del_target(struct OBJGRP *obj);
int DeleteEffect(int idx, int force);
void SfxDeleteParented(void *p, int a, int b);
void SuicideExplosion(float *pos, float rad);
void AudioSuicideBomb(float *pos);
float NormalVector(float *v);
void CreateDirMatrix(float (*mat)[4], float *dir, float *camz);
void StartEnemyDeathFX(float (*mat)[4]);
void kill_enemy(int num);

GDL_STATIC void uncouple_enemy(int idx)
{
    struct enemy *ep = &enemies[idx];
    struct item *gen;

    if (ep->prev_enemy >= 0) {
        enemies[ep->prev_enemy].next_enemy = ep->next_enemy;
        ep->prev_enemy = -1;
    }
    if (ep->next_enemy >= 0) {
        enemies[ep->next_enemy].prev_enemy = ep->prev_enemy;
        ep->next_enemy = -1;
    }
    if (ep->algorithm == 0x12) {
        lbl_00BDB1C0 = -1;
        ep->algorithm = -18;
    }
    if (ep->generator) {
        if (IB(ep->generator, 0xE1) == idx)
            IB(ep->generator, 0xE1) = (signed char)ep->prev_enemy;
        if (ep->algorithm == 0xF) {
            IB(ep->generator, 0xE3) = 0;
            IB(ep->generator, 0xDE) = 0;
        }
        gen = ep->generator;
        if (gen->info->type == 3) {
            if (IB(gen, 0xDE) > 0)
                IB(gen, 0xDE)--;
        } else {
            AudioEndGame(lbl_0011D608);
        }
        ep->generator = 0;
    }
}

GDL_STATIC void enemy_dies(struct enemy *ep, int player)
{
    int idx = ep - enemies;

    ep->health = 0;
    ep->state = 8;
    ep->area = (short)player;
    if (ep->algorithm == 0x12) {
        SuicideExplosion(ep->objgrp.coll_pos, level_data->ene_damage * 50.0);
        AudioSuicideBomb(ep->objgrp.coll_pos);
    }
    uncouple_enemy(idx);
}

GDL_STATIC void enemy_death_fx(struct enemy *ep)
{
    int pnum;
    struct player *pp;
    float mat[4][4];
    float dir[3];

    if (ep->closest >= 0) {
        pp = &players[ep->closest];
    } else {
        for (pnum = 0; pnum < 4; pnum++)
            if (players[pnum].state == 1)
                break;
        if (pnum >= 4)
            return;
        pp = &players[pnum];
    }
    if (!pp)
        return;
    mat[3][0] = ep->objgrp.worldmat[3][0];
    dir[0] = pp->objgrp.worldmat[3][0] - mat[3][0];
    mat[3][1] = ep->objgrp.worldmat[3][1];
    dir[1] = pp->objgrp.worldmat[3][1] - mat[3][1];
    mat[3][2] = ep->objgrp.worldmat[3][2];
    dir[2] = pp->objgrp.worldmat[3][2] - mat[3][2];
    NormalVector(dir);
    CreateDirMatrix(mat, dir, 0);
    StartEnemyDeathFX(mat);
}

void kill_enemy(int num)
{
    struct enemy *ep = &enemies[num];
    struct item *ip;
    int dropped = 0;
    char buf[32];
    char *p;

    if (lbl_00134218)
        return;
    ip = ep->gotitem;
    if (ip) {
        ep->gotitem = 0;
        dropped = 1;
    } else if (ep->type == 0x20) {
        sprintf(buf, lbl_0011D62C, LevelEnemyDesc(0x20));
        for (p = buf; *p; p++)
            *p = toupper(*p);
        ip = AddItem(1, 0x10, buf, 0);
    }
    if (ip) {
        if (dropped) {
            ip->minoff = 10;
            StartBagFX(ep->objgrp.attn_pos, 0.0f, (int)(intptr_t)ip);
        } else {
            ip->minoff = 0;
            MBTreeClearFlags(ip->objgrp.node, 2, 0);
            if (ip->info->type == 1)
                *(short *)((char *)ip + 0xEC) = 0x3C;
            ip->objgrp.worldmat[3][0] = ep->objgrp.worldmat[3][0];
            ip->objgrp.worldmat[3][1] = ep->objgrp.worldmat[3][1];
            ip->objgrp.worldmat[3][2] = ep->objgrp.worldmat[3][2];
            PlaceItem(ip);
        }
    }
    if (ep->type == 0x1B)
        enemy_death_fx(ep);
    ep->health = 0;
    ep->state = 0;
    del_target(&ep->objgrp);
    if (ep->shadow) {
        MBRemoveNode(ep->shadow, 0);
        ep->shadow = 0;
    }
    if (ep->specialfx >= 0)
        ep->specialfx = DeleteEffect(ep->specialfx, 1);
    if (ep->type == 0x1B)
        SfxDeleteParented(ep->objgrp.node, 0, -1);
    AtreeDelete(&ep->atree);
    enemy_delete_ok = 1;
    MBRemoveNode(ep->objgrp.node, 0);
    enemy_delete_ok = 0;
    ep->objgrp.node = 0;
    uncouple_enemy(num);
}

/* damage_enemy (0x3DD70, enemy.28b.c, nonmatching.txt): the whole of it, in
 * this file so it calls enemy_dies with the original's registers (ep in
 * ecx). cc.py drops it from enemy.28.c as outside that unit's range.
 * SetEnemyObj (0x3CD00, still asm) takes e_ptr in esi and type in ebx; the
 * stand-in only gives cl that convention, and objfix drops it. */
extern int did_action;
extern int NumInGamePlayers;
extern float EnemyShrink;
extern int lbl_00BAE760;
extern int lbl_00BAE83C;
extern int lbl_00BB2F60[5];    /* TextureDeath, one per base damage type (type & 0xf is 0-4) */
void heal_player(struct player *pp, float amt);
void AudioEnemyWeaponHit(int a, float *pos);
void AudioDeathShatter(float *pos);
void AudioDeathDies(float *pos);
void AudioSuicideYellKill(void);
void AudioEnemyDies(struct enemy *e, int snd);
void AudioEnemyHurt(struct enemy *e, int snd);
void CopyMat4(float (*src)[4], float (*dst)[4]);
void UpdateObjWorldMat(struct OBJGRP *obj);
void UpdateObjOffsets(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void AddExp(int player, int xp, int close);
void NewHelp(int num, int pnum, float *pos);
void do_heal_players(float amt, struct player *pp, struct OBJGRP *obj);
void ModifyDamage(float *dmg, int *flags, int armortype, float armor);
float get_enemy_fight(int type, float health);
void SetSkinFX(struct skinfx *skinfx, int texidx, int nframes, float rate, int repeat);
void MBTreeSetAmbientAdd(struct mbnode *node, int ambient, int subtree);
void AddEnemyHitCol(float *pos, struct OBJGRP *grp, int a, int b, int type, float hht);

#ifdef _MSC_VER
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
void SetEnemyObj(struct enemy *e, int type, int fresh);
#endif

/* Size-optimised: at /O2 it is 16 bytes over its range. At /O2 the logic and
 * instructions are the original's; only the registers differ (cl keeps the
 * shared constant 3 in ebx, not edx, so player reloads from the stack, and
 * pushes ebx at entry rather than after the early return), which looks like
 * the compiler version. */
#ifdef _MSC_VER
#pragma optimize("t", off)
#pragma optimize("s", on)
#endif
int damage_enemy(struct enemy *e_ptr, float damage, int player, int type,
                 float *hitpos, float *damagedir, int audio)
{
    struct enemy *e = e_ptr;
    struct player *p = 0;
    float tpos[3];
    float old_health;
    float mat1[4][4];
    float plvl, dlvl, f;
    int snd;

    old_health = e->health;
    if (e->state == 7 || e->state == 8 || e->type == 0x1f)
        return -1;
    if (player >= 0)
        p = &players[player];
    if (p)
        did_action = 1;
    if (e->type == 0x1e) {
        if (type & 0x200) {
            if (p && p->lv > 75)
                heal_player(p, ((p->lv - 75) * 0.032 + 0.2) * e->health);
            e->health = 0;
        } else if (e->state == 6) {
            if (audio)
                AudioEnemyWeaponHit(0x1e, e->objgrp.worldmat[3]);
            if (--e->endurance > 0)
                return 0;
            e->state = 1;
            if (audio)
                AudioDeathShatter(e->objgrp.worldmat[3]);
            CopyMat4(e->objgrp.worldmat, mat1);
            SetEnemyObj(e, e->type, 1);
            CopyMat4(mat1, e->objgrp.worldmat);
            UpdateObjWorldMat(&e->objgrp);
            UpdateObjOffsets(&e->objgrp, e->coll_offset, e->attn_offset);
            MBTreeClearFlags(e->objgrp.node, 2, 0);
            return 0;
        } else if (p && (p->atts.armortype & 0x80000)) {
            e->health -= 1.0;
            if (e->org_lvl == 2)
                AddExp(player, 1, -2);
            else
                p->health += 1.0;
        } else {
            e->health -= 1.0;
            if (p)
                NewHelp(0, player, p->objgrp.attn_pos);
        }
        if (e->health <= 0.0f) {
            if (audio)
                AudioDeathDies(e->objgrp.worldmat[3]);
            enemy_dies(e, player);
            if (p)
                p->save.stats[p->alttype].enemies_killed++;
            return 1;
        }
        return 0;
    }
    e->watchdog = 0;
    if ((type & 0x800000) && p) {
        plvl = damage;
        if (damage > e->health)
            plvl = e->health;
        do_heal_players(plvl, p, &e->objgrp);
    }
    if (player >= 0 && level_data->plevel > 0.0f) {
        f = 1.0f;
        dlvl = level_data->plevel;
        plvl = (float)p->lv;
        if (plvl < dlvl)
            f = 1.0 - (dlvl - plvl) * 0.01;
        else if (plvl > dlvl)
            f = (plvl - dlvl) * 0.1 + 1.0;
        damage *= f;
    }
    ModifyDamage(&damage, &type, e->atts.armortype, e->atts.armor);
    if (EnemyShrink < 1.0)
        damage += damage;
    if (player >= 0 && damage < 1.0)
        damage = 1.0f;
    e->damage += damage;
    if (type & 0xf)
        e->damagetype &= ~0xf;
    e->damagetype |= type;
    if (damagedir) {
        e->damagedir[0] += damagedir[0];
        e->damagedir[1] += damagedir[1];
        e->damagedir[2] += damagedir[2];
    }
    tpos[0] = e->objgrp.attn_pos[0];
    tpos[1] = e->objgrp.attn_pos[1];
    tpos[2] = e->objgrp.attn_pos[2];
    if (e->type == 0x1d) {
        if (NumInGamePlayers >= 3)
            damage *= 0.75;
        else if (NumInGamePlayers >= 2)
            damage *= 0.5;
    }
    if (damage <= 0.0f) {
        snd = 0;
    } else {
        e->damage_count++;
        snd = audio;
    }
    e->health -= Options.no_damage == 3 ? 10000.0 : damage;
    e->atts.fight = get_enemy_fight(e->type, e->health);
    if (e->algorithm == 0xc) {
        if (e->mode1 < 2 && e->generator) {
            e->generator->data.gen.flags = 7;
            e->generator->data.gen.num_generated = 3;
        }
    } else if (e->algorithm == 0xf) {
        if (e->generator)
            e->generator->data.gen.ai = 0;
    }
    if (e->health <= 0.0) {
        if (e->type == BossType) {
            if (old_health > 0.0 && p)
                p->save.stats[p->alttype].enemies_killed++;
            return 1;
        }
        if (snd) {
            if (e->algorithm == 0x12)
                AudioSuicideYellKill();
            AudioEnemyDies(e, snd);
        }
        enemy_dies(e, player);
        if (p)
            p->save.stats[p->alttype].enemies_killed++;
        if (player >= -1) {
            if (e->objgrp.node) {
                if (e->type == 0x1d && !(type & 0xf))
                    SetSkinFX(&e->skinfx, lbl_00BAE760, 0xf, 0.5f, 0);
                else if (e->type == 0xb && !(type & 0xf))
                    SetSkinFX(&e->skinfx, lbl_00BAE83C, 10, 0.5f, 0);
                else if (e->type == 5 && !(type & 0xf))
                    SetSkinFX(&e->skinfx, lbl_00BAE83C, 10, 0.5f, 0);
                else if (e->hht > 2.0)
                    SetSkinFX(&e->skinfx, lbl_00BB2F60[type & 0xf], 10, 0.5f, 0);
                MBTreeSetAmbientAdd(e->objgrp.node, 999, 1);
            }
            if (!(type & 0x1000000) && e->type != BossType)
                AddEnemyHitCol(tpos, &e->objgrp, type, 1, e->type, e->hht);
        }
        return 1;
    }
    if (snd)
        AudioEnemyHurt(e, snd);
    if (!(type & 0x1000000) && e->type != BossType) {
        if (hitpos && e->hht >= 4.0) {
            tpos[0] = hitpos[0];
            tpos[1] = hitpos[1];
            tpos[2] = hitpos[2];
        }
        AddEnemyHitCol(tpos, &e->objgrp, type, 0, e->type, e->hht);
    }
    return 0;
}
#ifdef _MSC_VER
#pragma optimize("", on)
#endif
