/* code\game\sfx.c: DeleteEffect (0x7AA90-0x7AC60), freeing an effect slot:
 * its help message, the quest effects, its child effect, animation tree and
 * node, then the slot's fields.
 *
 * Matching, written from the disassembly.
 * ZeroEffect (0x79B10) takes idx in eax; cl gives it that convention only
 * with its body here, so this unit carries a copy as a static (cc.py drops
 * it: it lies outside the unit). */
#include "shared/mb_node.h"
#include "shared/objgrp.h"
#include "shared/player.h"

struct polyinst;
struct item;

#include "game/effect.h"

void NewHelp(int type, int player, float *pos);
void AtreeDelete(struct atree *atree);
void SfxDeleteParented(struct mbnode *node, int a, int b);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void MBRemovePolyInst(struct polyinst *poly);

extern struct effect Effects[64];
extern struct player players[4];
extern float ATime;
extern int SfxId;
extern int QuestWeaponSfx;
extern int QuestWallSfx;
extern float unitmat[4][4];

/* 0x79B10, asm; a copy of sfx.9.c's draft for its register argument. */
static void ZeroEffect(int idx)
{
    struct effect *e = &Effects[idx];

    e->vel[0] = 0;
    e->vel[1] = 0;
    e->vel[2] = 0;
    e->pyrvel[0] = 0;
    e->pyrvel[1] = 0;
    e->pyrvel[2] = 0;
    if (e->node && !(e->flags & 0x20000))
        CopyMat3(unitmat, e->node->mat);
    e->colrad = 1.0f;
    e->weight = 0;
    e->dragx = 0;
    e->dragz = 0;
    e->fxhit = 0;
    e->fxmorph = 0;
    e->fxmorph2 = 0;
    e->hit_audio = 0;
    e->wall_sound = 0;
    e->damagedelay = 0;
    if (e->streak)
        MBRemovePolyInst(e->streak);
    e->streak = 0;
    e->minendtime = 0;
    e->childfx = -1;
}

int DeleteEffect(int idx, int force)
{
    struct effect *e;
    int owner;

    if (idx < 0 || idx >= 64)
        return -1;
    e = &Effects[idx];
    if (!force && e->minendtime > 0.0 && ATime < e->minendtime)
        return idx;
    if (!e->hitcount && e->type >= 0x23 && e->type <= 0x26
        && e->owner >= 1 && e->owner <= 4) {
        owner = e->owner;
        NewHelp(0x12, owner - 1, players[owner - 1].objgrp.attn_pos);
    }
    if (idx == QuestWeaponSfx)
        QuestWeaponSfx = -1;
    if (idx == QuestWallSfx)
        QuestWallSfx = -1;
    if (e->endtime > 0.0f && e->childfx >= 0) {
        DeleteEffect(e->childfx, 1);
        e->childfx = -1;
    }
    if (e->atree.root)
        AtreeDelete(&e->atree);
    if (e->node) {
        if (e->node->child)
            SfxDeleteParented(e->node, 0, -1);
        MBRemoveNode(e->node, 1);
    }
    e->id = (short)SfxId;
    e->type = 0;
    e->hitcount = 0;
    e->node = 0;
    e->childfx = -1;
    e->endtime = 0;
    e->fxfade = 0;
    e->morphtime = 0;
    e->webtime = 0;
    e->maxtime = 0;
    e->flags = 0;
    e->damagetype = 0;
    e->damageradius = 0;
    e->damage = 0;
    e->hitscale = 1.0f;
    e->mindp = -1.0f;
    e->owner = 0;
    e->dmgdebug = 0;
    e->targetnode = 0;
    e->additem = 0;
    if (++SfxId >= 0x7F00)
        SfxId = 0x100;
    e->lightrad = 0;
    ZeroEffect(idx);
    return -1;
}
