/* code\game\sfx.c: ZeroEffect (0x79B10-0x79BD0), resetting an effect slot's
 * velocities, matrix, collision and sound fields. idx arrives in eax, which
 * cl only gives a static with a caller in the unit, so this carries a copy of
 * DeleteEffect (cc.py drops it: it lies outside the unit). */
#include "shared/gdl_static.h"
#include "shared/mb_node.h"
#include "shared/objgrp.h"
#include "shared/player.h"

struct polyinst;
struct item;

/* PDB struct effect, 0xF0 bytes. */
struct effect {
    float lightcolor[4];                     /* 0x00 */
    float lightrad;                          /* 0x10 */
    struct mbnode *node;                     /* 0x14 */
    struct atree atree;                      /* 0x18 */
    int type;                                /* 0x60 enum fx_type */
    int flags;                               /* 0x64 */
    float endtime;                           /* 0x68 */
    float maxtime;                           /* 0x6C */
    float minendtime;                        /* 0x70 */
    float morphtime;                         /* 0x74 */
    float webtime;                           /* 0x78 */
    float damagedelay;                       /* 0x7C */
    float vel[3];                            /* 0x80 */
    float pyrvel[3];                         /* 0x8C */
    float colrad;                            /* 0x98 */
    float mindp;                             /* 0x9C */
    float weight;                            /* 0xA0 */
    float dragx;                             /* 0xA4 */
    float dragz;                             /* 0xA8 */
    float damage;                            /* 0xAC */
    float hitscale;                          /* 0xB0 */
    int damagetype;                          /* 0xB4 enum DMG_TYPE */
    float damageradius;                      /* 0xB8 */
    short owner;                             /* 0xBC */
    short fxhit;                             /* 0xBE */
    short fxmorph;                           /* 0xC0 */
    short fxmorph2;                          /* 0xC2 */
    short hitcount;                          /* 0xC4 */
    short debugcount;                        /* 0xC6 */
    float fxfade;                            /* 0xC8 */
    int hit_audio;                           /* 0xCC */
    int wall_sound;                          /* 0xD0 */
    struct polyinst *streak;                 /* 0xD4 */
    float streakfwdmul;                      /* 0xD8 */
    float streakscale;                       /* 0xDC */
    struct mbnode *dmgdebug;                 /* 0xE0 */
    struct mbnode *targetnode;               /* 0xE4 */
    short childfx;                           /* 0xE8 */
    short id;                                /* 0xEA */
    struct item *additem;                    /* 0xEC */
}; /* 0xF0 */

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
GDL_STATIC void ZeroEffect(int idx)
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

#ifdef _MSC_VER
/* A stand-in for cl's register convention; sfx.5c.c has the real one. */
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
#endif
