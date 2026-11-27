/* code\game\player.c, ninth part: 0x663A0-0x667E0 (_remove_player_geo to
 * _player_can_be_damaged). kill_got_it, player_dies and drop_keys are
 * register-argument statics: kill_got_it (0x61980) is here for player_dies'
 * call (cc.py drops it; player.26.c, which includes this file, keeps it),
 * and do_heal_players (asm, dropped by
 * cc.py) is a stand-in that calls player_dies and drop_keys, whose real
 * callers lie elsewhere in the original object.
 *
 * _damage_player (0x667E0) is non-matching (player.9c.c compiles it, this unit
 * drops it): the C below follows the
 * control flow (state/boss/difficulty gates, ModifyDamage, block and reflect
 * reduction, health and damagetype updates, the need-food and pain sounds) but
 * comes out 3 bytes short. Our cl folds the second state test (== 4) away
 * after the first (!= 1); the original keeps it, and reading state through a
 * volatile view there brings it back and with it the original's registers
 * (1 in ebx, lvl in ebp, type in edi, then type in ebx and damagedir in edi).
 * What is left: the original pushes edi only after the first early return
 * and gives each early return its own epilogue, puts res at -4 (ours -0xc),
 * and stores dmg to its slot at the join after the block test where ours
 * keeps it on the FPU stack. Declaration order, a volatile dmg and the
 * permuter did not move these. The names are the PDB's; res is volatile
 * because the original keeps it in a stack slot (stored 0 at entry, reloaded
 * at each return). The double-precision constants (1.570796327, 3.141592654,
 * 6.283185308, 0.0666666666) are the original's literals; the arc test
 * `ang > pi/2 && ang < -pi/2` is what the original compiles (it never holds,
 * so only a null dir blocks fully). */
#include "shared/gdl_static.h"
#include "game/player.h"
#include "game/items.h"
#include "shared/gauntworld.h"
#include "shared/enemy.h"

extern int lbl_00134218;
extern int lbl_00BED088;                         /* BossType */
extern int lbl_00BED368;
extern int lbl_00BD4C00;                         /* current world */
extern struct blitinst *lbl_00136A04;
extern char lbl_00124C24[];
extern char lbl_00124C58[];
extern char lbl_00124C84[];
extern char lbl_00124C88[];
extern float lbl_00BB4F50[3];
extern float unitmat[4][4];
extern int It;
extern int Options[12];
extern int BossIndex;
extern float Time;
extern int ITime;

double atan2(double y, double x);
#pragma intrinsic(atan2)
void ModifyDamage(float *dmg, int *flags, int armortype, float armor);
void StartBlockFX(int plyr, float f);
int NewHelp(int num, int pnum, float *pos);
void do_vibe(int plyr, int level, int frames);
void AudioNeedFood(int which, int plyr);
void AudioPlayerPain(int plyr);
void AudioPlayerSeverePain(int plyr);
void AudioPlayerPoison(int plyr);
void AudioPlayerHit(int plyr, int hit);

void AudioEndGame(char *fmt, ...);
void AudioPlayerDies(int plyr);
void MBPsysSetDebugNode(struct mbnode *node, int a);
void DelSpecialTexmod(int idx);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void AtreeDelete(struct atree *atree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void SfxDeleteParented(struct mbnode *node, int a, int plyr);
void ClearPlyrData(int index);
void CopyMat4(float (*src)[4], float (*dst)[4]);
struct item *AddItem(int type, int subtype, char *desc, float (*mat)[4]);

GDL_STATIC void kill_got_it(int who)
{
    int i;

    for (i = 0; i < 24; i++) {
        if (got_it[i].who == who) {
            got_it[i].mode = 0;
            if (got_it[i].bkpic) {
                MBRemoveBlit(got_it[i].bkpic);
                got_it[i].bkpic = 0;
            }
            if (got_it[i].pic) {
                MBRemoveBlit(got_it[i].pic);
                got_it[i].pic = 0;
            }
        }
    }
}

void remove_player_geo(int plyr)
{
    struct player *pp = &players[plyr];

    if (pp->rhand)
        MBPsysSetDebugNode(pp->rhand, 1);
    if (pp->lhand)
        MBPsysSetDebugNode(pp->lhand, 1);
    if (pp->head)
        MBPsysSetDebugNode(pp->head, 1);
    if (pp->weap_texmod >= 0)
        DelSpecialTexmod(pp->weap_texmod);
    if (pp->weapnode) {
        MBRemoveNode(pp->weapnode, 0);
        pp->weapnode = 0;
    }
    if (pp->familiar.root)
        AtreeDelete(&pp->familiar);
    if (pp->special_anim.root)
        AtreeDelete(&pp->special_anim);
    if (pp->weapfxtree.root)
        AtreeDelete(&pp->weapfxtree);
    if (pp->weapspecial) {
        MBRemoveNode(pp->weapspecial, 0);
        pp->weapspecial = 0;
    }
    if (pp->shield) {
        MBRemoveNode(pp->shield, 0);
        pp->shield = 0;
    }
    if (pp->helmet) {
        MBRemoveNode(pp->helmet, 0);
        pp->helmet = 0;
    }
    if (pp->cloak) {
        MBRemoveNode(pp->cloak, 0);
        pp->cloak = 0;
    }
    if (pp->ittag) {
        MBRemoveNode(pp->ittag, 0);
        pp->ittag = 0;
    }
    if (pp->hand_of_death) {
        MBRemoveNode(pp->hand_of_death, 0);
        pp->hand_of_death = 0;
    }
    if (pp->mikey_obj_atree.root)
        AtreeDelete(&pp->mikey_obj_atree);
    pp->mikey_dropped_flag = 0;
    if (pp->mikey_obj_atree.root)
        AtreeDelete(&pp->mikey_obj_atree);
    if (pp->mikey_objgrp.node) {
        MBRemoveNode(pp->mikey_objgrp.node, 1);
        pp->mikey_objgrp.node = 0;
    }
    if (pp->mikey_objgrp.node && pp->mikey_objgrp.node->child)
        AudioEndGame(lbl_00124C24);
    if (pp->objgrp.node && pp->objgrp.node->child) {
        while (pp->objgrp.node->child->next)
            MBNodeSetParent(pp->objgrp.node->child->next, pp->objgrp.node->parent);
    }
    SfxDeleteParented(pp->objgrp.node, 1, plyr);
    AtreeDelete(&pp->atree);
    if (pp->objgrp.node) {
        if (pp->objgrp.node->child)
            AudioEndGame(lbl_00124C58);
        MBRemoveNode(pp->objgrp.node, 1);
        pp->objgrp.node = 0;
    }
    MBRemoveNode(pp->shadow, 0);
    pp->shadow = 0;
    ClearPlyrData(plyr);
}

void GetPlayerPos(int plyr, float *pos)
{
    pos[0] = players[plyr].objgrp.worldmat[3][0];
    pos[1] = players[plyr].objgrp.worldmat[3][1];
    pos[2] = players[plyr].objgrp.worldmat[3][2];
}

void GetPlayerColPos(int plyr, float *pos)
{
    pos[0] = players[plyr].objgrp.coll_pos[0];
    pos[1] = players[plyr].objgrp.coll_pos[1];
    pos[2] = players[plyr].objgrp.coll_pos[2];
}

GDL_STATIC void player_dies(int plyr)
{
    struct player *pp = &players[plyr];

    AudioPlayerDies(plyr);
    pp->state = 8;
    pp->just_killed = 4;
    pp->health = 0;
    pp->power = 0;
    kill_got_it(plyr);
    if (It == plyr) {
        It = -1;
        if (lbl_00136A04) {
            MBRemoveBlit(lbl_00136A04);
            lbl_00136A04 = 0;
        }
    }
}

GDL_STATIC void drop_keys(struct player *pp)
{
    float mat[4][4];
    struct item *item;

    if (pp->keys > 0 && lbl_00BD4C00 != 13) {
        CopyMat4(unitmat, mat);
        mat[3][0] = lbl_00BB4F50[0];
        mat[3][1] = lbl_00BB4F50[1];
        mat[3][2] = lbl_00BB4F50[2];
        CopyMat4(pp->objgrp.worldmat, mat);
        if (lbl_00BED088 < 0) {
            item = AddItem(1, 2, pp->keys == 1 ? lbl_00124C84 : lbl_00124C88, mat);
            if (item)
                ITEM_DATA_AMT(item) = pp->keys;
        }
    }
    pp->keys = 0;
}

int player_can_be_damaged(struct player *pp)
{
    if ((pp->action < 0x58 || pp->action > 0x5a) && pp->attack_type < 11
        && !(pp->anim_flag & 0x10) && !pp->partner)
        return 1;
    return 0;
}

int damage_player(int player, float damage, int sound_flag, int type, float *damagedir)
{
    float dmg;
    float old_health;
    volatile int res = 0;
    struct player *pp = &players[player];
    int lvl = 0;
    double ang;
    int oldhp;
    int newhp;

    if (players[player].state != 1 || lbl_00134218)
        return 0;
    if (type & 0x200)
        return 0;
    if (!player_can_be_damaged(pp))
        return 0;
    if (Options[0] >= 2)
        lvl = Options[0];
    else if (Options[0] >= 1 && damage != -1.0f)
        lvl = 1;
    if (!(type & 0x8000)) {
        if (lvl > 2)
            return 0;
        if (((volatile struct player *)players)[player].state == 4)
            return 0;
        if (lbl_00BED368)
            return 0;
        if (lbl_00BED088 >= 0 && BossIndex >= 0 && enemies[BossIndex].state != 1)
            return 0;
        if (damage > 1.0)
            damage *= level_data->damagemul;
    }
    ModifyDamage(&damage, &type, pp->atts.armortype, pp->atts.armor);
    if ((type & 0x40000000) && (pp->atts.special & 1)) {
        damage = 0;
    } else if (damage > 1.0f) {
        if (pp->anim_flag & 0x600) {
            if (pp->anim_flag & 0x200) {
                if (damagedir) {
                    ang = atan2(damagedir[0], damagedir[2]) - pp->faceang;
                    if (ang > 3.141592654)
                        ang -= 6.283185308;
                    else if (ang < -3.141592654)
                        ang += 6.283185308;
                    if (ang > 1.570796327 && ang < -1.570796327)
                        dmg = 0;
                    else
                        dmg = damage * 0.5;
                } else {
                    dmg = 0;
                }
            } else {
                dmg = damage * 0.5;
            }
            if (damage - dmg > 2.0 && pp->timer.block <= 0) {
                float dtime = dmg * 0.01 < 0.333 ? 0.333
                              : dmg * 0.01 > 1.0 ? 1.0 : dmg * 0.01;

                StartBlockFX(pp->index, dtime);
                pp->timer.block = (short)(dtime * 60.0);
                pp->anim_flag |= 0x2000;
            }
            if (type & 0x10160) {
                type = (type & 0xfffefe9f) | 0x10;
                damage = dmg;
            } else {
                type &= ~0x10;
                damage = dmg;
            }
        } else if (damage > 15.0f && (type & 0x10160) && !(pp->anim_flag & 0x2000)
                   && Time > 60.0) {
            NewHelp(0x7d, pp->index, pp->objgrp.attn_pos);
        }
    }
    old_health = pp->health;
    if (damage < 0.0) {
        pp->health -= damage;
        if (type & 0x8000) {
            if (type & 0xf)
                pp->damagetype &= ~0xf;
            pp->damagetype |= type;
            if (damagedir) {
                pp->damagedir[0] += damagedir[0];
                pp->damagedir[1] += damagedir[1];
                pp->damagedir[2] += damagedir[2];
            }
        }
    } else {
        if (lvl == 0 && !(type & 0x8000))
            pp->health -= damage;
        pp->damage += damage;
        if (lvl < 2) {
            if (type & 0xf)
                pp->damagetype &= ~0xf;
            if (damage <= 2.0f)
                type &= 0xfffefe8f;
            pp->damagetype |= type;
            if (damagedir) {
                pp->damagedir[0] += damagedir[0];
                pp->damagedir[1] += damagedir[1];
                pp->damagedir[2] += damagedir[2];
            }
            if (damage > 0.0f) {
                if (type & 0x800)
                    pp->stuntime = Time + 1.0;
                if (type & 0x1000)
                    pp->stuntime = Time + 0.0666666666;
                if (type & 0x10040)
                    do_vibe(player, 3, 30);
                else if (type & 0x120)
                    do_vibe(player, 2, 20);
                else if (type & 0x90)
                    do_vibe(player, 1, 15);
                else
                    do_vibe(player, 0, 10);
            }
        }
    }
    if (pp->health < 1.0) {
        player_dies(player);
        res = 1;
        return res;
    }
    oldhp = (int)(old_health + 0.5);
    newhp = (int)(pp->health + 0.5);
    if (damage > 0.0f)
        pp->total_damage += damage;
    if (oldhp > 150 && newhp <= 150) {
        if (!NewHelp(0xd, player, pp->objgrp.attn_pos))
            AudioNeedFood(1, player);
    } else if (oldhp > 50 && newhp <= 50) {
        if (ITime % 2 == 0)
            AudioNeedFood(2, player);
        else
            AudioNeedFood(3, player);
    } else {
        if (sound_flag == 2) {
            if (damage > 0.0f)
                AudioPlayerPain(player);
            pp->total_damage = 0;
            return res;
        }
        if (sound_flag == 3) {
            AudioPlayerSeverePain(player);
            pp->total_damage = 0;
            return res;
        }
        if (sound_flag != 0) {
            if (oldhp - newhp > 60) {
                if (damage > 0.0f)
                    AudioPlayerPain(player);
                pp->total_damage = 0;
                return res;
            }
            if (pp->total_damage >= 30.0) {
                pp->total_damage -= 30.0;
                if (damage > 0.0f)
                    AudioPlayerPain(player);
                return res;
            }
        }
    }
    if (sound_flag == 1) {
        if (type & 0x800) {
            if (damage > 0.0f) {
                AudioPlayerPoison(player);
                return res;
            }
        } else if (pp->timer.pain <= 0) {
            int hit = 0;

            if (type & 0x20000)
                hit = 1;
            else if (type & 0x40000)
                hit = 2;
            if (damage > 0.0f)
                AudioPlayerHit(player, hit);
            pp->timer.pain = 30;
        }
    }
    return res;
}


/* The stand-in caller (see the top); 64-bit builds declare the real one
 * (the port's stub until it is C). */
#ifdef _MSC_VER
void do_heal_players(void)
{
    player_dies(0);
    drop_keys(&players[0]);
}
#else
void do_heal_players(void);
#endif
