/* code\game\sfx.c, fifteenth part: 0x7C780-0x7EA86 (_ProcessEffects).
 * ZeroEffect, UpdateFXStreak and SfxSkipItem are register-argument statics
 * (eax; esi and edi; esi, ebx and edi) defined earlier in the file and still
 * asm; their copies here give the calls the same conventions, and cc.py drops
 * them (symbols_manual.txt names them under their COFF names).
 *
 * What the match hangs on: the locals are declared in the PDB's order (it
 * sets the frame layout), every collision stage after the first is guarded
 * by !kill_flag rather than jumping to the end (cl threads the guards and
 * keeps what they prove), and the repeat stores in the kill path go through
 * an animinfo pointer, which keeps them after the life stores. */
#include "game/atree.h"
#include "shared/player.h"
#include "shared/enemy.h"
#include "shared/item.h"
#include "shared/world.h"
#include "game/camera.h"
#include "game/critter.h"

double fabs(double);
#pragma intrinsic(fabs)

/* The item info row fields read here. */
struct iteminfo_fx {
    int type;                   /* 0x00 */
    int subtype;                /* 0x04 */
    int f08;
    float colrad;               /* 0x0C */
};

struct iteminfo_row {
    int type;                   /* 0x00 */
    char pad04[0x48];
    struct atreeheader *header; /* 0x4C; the row is 0x50 on the Xbox, wider on 64-bit builds (game/items.h) */
};

#define ITEM_KIND(it) (((short *)&(it)->data)[0])     /* 0xDC */
#define ITEM_TIMER(it) (((short *)&(it)->data)[8])    /* 0xEC */
#define ITEM_INFO(it) ((struct iteminfo_fx *)(it)->info)

/* Effect headers: 12 bytes each. */
struct fxhdr {
    struct atreeheader *hdr;
    int zmod;
    int alpha;
};

/* Effects[] entry, 0xF0 bytes. */
struct effect {
    float color[3];             /* 0x00 */
    char pad0c[4];
    float light;                /* 0x10 */
    struct mbnode *node;        /* 0x14 */
    struct atree atree;         /* 0x18 */
    int type;                   /* 0x60 */
    unsigned int flags;         /* 0x64 */
    float life;                 /* 0x68 */
    float duration;             /* 0x6C */
    float expire;               /* 0x70 */
    float morphtime;            /* 0x74 */
    float hold;                 /* 0x78 */
    float fadein;               /* 0x7C */
    float vel[3];               /* 0x80 */
    float rot[3];               /* 0x8C */
    float size;                 /* 0x98 */
    float cone;                 /* 0x9C */
    float grav;                 /* 0xA0 */
    float dragx;                /* 0xA4 */
    float dragz;                /* 0xA8 */
    float damage;               /* 0xAC */
    float scale;                /* 0xB0 */
    unsigned int dmgflags;      /* 0xB4 */
    float exprad;               /* 0xB8 */
    short owner;                /* 0xBC */
    short hitfx;                /* 0xBE */
    short morphA;               /* 0xC0 */
    short morphB;               /* 0xC2 */
    short hitcount;             /* 0xC4 */
    short padc6;
    float fade;                 /* 0xC8 */
    int sound;                  /* 0xCC */
    int sound2;                 /* 0xD0 */
    void *poly;                 /* 0xD4 */
    float streak;               /* 0xD8 */
    float streakval;            /* 0xDC */
    struct mbnode *dmgnode;     /* 0xE0 */
    struct mbnode *target;      /* 0xE4 */
    short parent;               /* 0xE8 */
    short id;                   /* 0xEA */
    struct item *item;          /* 0xEC */
};

extern struct effect Effects[];
extern struct fxhdr EffectHeaders[0xda];
extern int lbl_00BAE838;
#define NumEffects lbl_00BAE838
extern int help;
extern int paused;
extern float SPF;
extern float ATime;
extern float Time;
extern float unitmat[4][4];
extern float lbl_00BD4B94;              /* FloorPos default y */
/* Camera 0's fields, which the original reaches by their own addresses:
 * through the slots, so other builds, where they aren't separate objects and
 * struct CAMERA is bigger, reach the same fields. */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];   /* the camera slots */
#define lbl_00BEB604 (lbl_00BEB5E0[0].mat[2])   /* camera z axis */
/* The wall normal of the last collision, 0x10 into _gp.c's lbl_00BAC080. */
extern unsigned char lbl_00BAC080[0x48];
#define lbl_00BAC090 ((float *)(lbl_00BAC080 + 0x10))
extern void *lbl_00BAC064;              /* obj_col_obj (game/worldcol.h), tested here as the last wall */
extern int lbl_00BEAB60;                /* critters in use */
extern int lbl_00BD4B20;
extern int lbl_00BED088;
#define BossType lbl_00BED088
extern int lbl_00BD4908;                /* level item model index */
extern int QuestWallSfx;
#define lbl_00BAC2A8 ((struct iteminfo_row *)WorldInfo.iteminfo) /* WorldInfo.iteminfo (0xBAC2A8) */
extern struct mbnode *lbl_00BAE764;
extern float lbl_001277BC;
extern float lbl_001277C0;
extern char lbl_001277C4[];
extern char lbl_001277D0[];
extern char lbl_001277E0[];
extern unsigned int fw_color[];
extern int WallHitEffects[];

void CopyMat3(float (*a)[4], float (*b)[4]);
void CopyMat4(float (*a)[4], float (*b)[4]);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
void UnparentMatrix(float (*mat)[4], struct mbnode *pnode);
float NormalVector(float *v);
float NormalVector2D(float *v);
void CreateDirMatrix(float (*mat)[4], float *dir, float *camz);
void PitchMat3(float angle, float (*uv)[4]);
void YawMat3(float angle, float (*uv)[4]);
void RollMat3(float angle, float (*uv)[4]);
void ReflectVector(float *out, float *norm, float *in);
int RandInt(int max);
float Random(float max);
void MBRemovePolyInst(void *poly);
void MBPolyInstUpdateVerts(void *poly, int n, float *verts);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
unsigned int MBPosLightNew(float *pos, float *color, float radius, float atten);
void MBPsysFirework(int a, struct mbnode *node, float rad, int b, int count,
                    unsigned int c1, unsigned int c2, unsigned int c3, float f1,
                    float f2, float f3);
int MBOX_FindObject(char *name);
void MBSetObject(struct mbnode *node, int mbidx);
int MBOX_FindTexture_Sub(char *name, void *tex, int mbidx_min, int mbidx_max, int err);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);
void DeleteEffect(int idx, int flag);
void ChangeEffect(int idx, int type, int mbflags);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
void SfxSetParent(int idx, struct mbnode *parent);
void PlaceEffectOnFloor(int idx, float (*mat)[4]);
void DmgFxUpdate(int idx, float rad);
void DmgFxAdd(int idx);
int ItemLineCollide(float *startpos, float *endpos, float *tgtpos, float rad, int any);
int damage_player(int pnum, float damage, int show, unsigned int flags, float *dir);
void CritterDamagedPlayer(int pnum, int crit, float damage);
struct player *MissileCollidePlayer(float *p1, float *p2, float *colp, float rad);
void StartEnemyGrid(float *pos, float rad);
int NextGridEnemy(void);
int damage_enemy(struct enemy *ep, float damage, int pnum, unsigned int flags,
                 float *colp, float *dir, int type);
void PlayerDamagedEnemy(struct player *pp, struct enemy *ep, int e_oldstate,
                        int kill, int close);
int MissileCollideEnemy(float *p1, float *p2, float *colp, float rad, int owner,
                        int check, int start);
void CritterCollideStart(float *pos, float rad, struct crit_inst *skip);
struct crit_inst *CritterExpCollide(float *pos, float rad, float *zuv, float cone,
                                  float *dir, int id, float hittime);
struct crit_inst *CritterLineCollide(float *p1, float *p2, float *colp, float rad,
                                   int id, float hittime, int flag);
void CritterSetFxHitTime(struct crit_inst *cr, int id, float hittime);
int CritterDamage(struct crit_inst *cr, float damage, int pnum, unsigned int flags,
                  float *colp, float *dir, int type);
void StartItemGrid(float *pos, float rad);
int NextGridItem(void);
float ItemCollSub(struct item *it, float *p1, float *p2, float *colp, float rad,
                  float rad2);
void HealItem(struct item *it, struct player *pp, float frac);
float DamageItem(struct item *item, float damage, int flags, int pnum);
void PlayerDamagedItem(struct player *pp, struct item *it, int destroyed);
struct item *WeaponItemCollide(float *p1, float *p2, float *colp, float rad, int flag,
                               int pnum);
struct item *AddItem(int type, int subtype, char *desc, float (*mat)[4]);
void PlaceItem(struct item *item);
struct worldobj *WeaponWallCollide(float *startp, float *endp, float *collp,
                                   float rad);
unsigned int WorldObjGetAllFlags(struct worldobj *wobj);
void WorldObjectExplode(struct worldobj *wobj, float *pos);
float FloorPos(float *pos, float defy, float rad, int nocol);
void BossGenerateEnemy(float (*mat)[4]);
void AudioWeaponReflect(int a, float *pos);
void AudioLegendItem(int a, float *pos);
void AudioSplash(float *pos);
void AudioEffect(int snd, float *pos);

/* Copy of the asm ZeroEffect (0x79B10), for its calling convention. */
static void ZeroEffect(int idx)
{
    struct effect *e = &Effects[idx];

    e->vel[0] = 0;
    e->vel[1] = 0;
    e->vel[2] = 0;
    e->rot[0] = 0;
    e->rot[1] = 0;
    e->rot[2] = 0;
    if (e->node && !(e->flags & 0x20000))
        CopyMat3(unitmat, e->node->mat);
    e->size = 1.0f;
    e->grav = 0;
    e->dragx = 0;
    e->dragz = 0;
    e->hitfx = 0;
    e->morphA = 0;
    e->morphB = 0;
    e->sound = 0;
    e->sound2 = 0;
    e->fadein = 0;
    if (e->poly)
        MBRemovePolyInst(e->poly);
    e->poly = 0;
    e->expire = 0;
    e->parent = -1;
}

/* Copy of the asm UpdateFXStreak (0x79D60), for its calling convention. */
static void UpdateFXStreak(struct effect *e, float *pos)
{
    float w0, w1, len, s;
    float dir[3];
    float side[3];
    float b[3];
    float verts[4][3];

    w0 = e->streakval * 0.8;
    w1 = e->streakval * 0.1;
    len = e->duration - (e->life - ATime);
    if (len > e->streakval * 0.49999999949999996)
        len = e->streakval * 0.49999999949999996;
    dir[0] = e->vel[0];
    dir[1] = e->vel[1];
    dir[2] = e->vel[2];
    NormalVector(dir);
    side[0] = lbl_00BEB604[2] * dir[1] - lbl_00BEB604[1] * dir[2];
    side[1] = lbl_00BEB604[0] * dir[2] - lbl_00BEB604[2] * dir[0];
    side[2] = lbl_00BEB604[1] * dir[0] - lbl_00BEB604[0] * dir[1];
    s = NormalVector(side);
    if (s < 0 && s > -0.25)
        s = -0.25f;
    else if (s >= 0 && s < 0.25)
        s = 0.25f;
    side[0] *= s;
    side[1] *= s;
    side[2] *= s;
    s = e->streak * 0.0333333333;
    b[0] = e->vel[0] * s + pos[0];
    b[1] = e->vel[1] * s + pos[1];
    b[2] = e->vel[2] * s + pos[2];
    len = -len;
    verts[0][0] = side[0] * w1 + len * e->vel[0] + pos[0];
    verts[0][1] = side[1] * w1 + len * e->vel[1] + pos[1];
    verts[0][2] = side[2] * w1 + len * e->vel[2] + pos[2];
    verts[1][0] = side[0] * w0 + b[0];
    verts[1][1] = side[1] * w0 + b[1];
    verts[1][2] = side[2] * w0 + b[2];
    w0 = -w0;
    verts[2][0] = w0 * side[0] + b[0];
    verts[2][1] = w0 * side[1] + b[1];
    verts[2][2] = w0 * side[2] + b[2];
    w1 = -w1;
    verts[3][0] = w1 * side[0] + len * e->vel[0] + pos[0];
    verts[3][1] = w1 * side[1] + len * e->vel[1] + pos[1];
    verts[3][2] = w1 * side[2] + len * e->vel[2] + pos[2];
    MBPolyInstUpdateVerts(e->poly, 4, verts[0]);
}

/* Copy of the asm SfxSkipItem (0x79FE0), for its calling convention:
 * 1 to skip the item, 2 to heal it. The PDB has (ip, flags, dmgtype); with
 * that order this body takes ip in edi, so flags comes first here. The store
 * makes the copy impure, as the original is to its callers: otherwise cl
 * sinks the WeaponItemCollide call below the dmgflags test. */
static int SfxSkipItem(int flags, struct item *ip, int dmgtype)
{
    int sub = ITEM_INFO(ip)->subtype;
    int skip = 0;

    switch (ITEM_INFO(ip)->type) {
    case 3:
        if (flags & 0x1000)
            skip = 1;
        return skip;
    case 10:
        if (sub != 0x29 && (flags & 0x1000))
            skip = 1;
        if (dmgtype & 0x200)
            skip = 1;
        if (ip->armor == -1 && !(dmgtype & 0x400))
            skip = 1;
        if (skip && (dmgtype & 0x800000))
            return 2;
        return skip;
    case 2:
        if (sub == 0x2b && (flags & 0x1000))
            skip = 1;
        break;
    case 1:
        if (flags & 0x100) {
            if ((dmgtype & 0x800000) && (sub == 3 || sub == 1))
                skip = 2;
            else
                skip = 1;
        }
        break;
    case 8:
        QuestWallSfx = 0;
        return (dmgtype & 0x800000) ? 2 : 1;
    case 4:
        if (ip->active & 1)
            return 1;
        if (dmgtype & 0x200)
            return skip;
    default:
        if (flags & 0x100)
            skip = 1;
        break;
    }
    if (ip->armor == -1 && !(dmgtype & 0x600))
        skip = 1;
    return skip;
}

/* An item whose info row's kind is 4. Inlined: written as an if/else or a
 * ternary in the caller, cl lays the skip = 0 arm out first. */
static __inline int IsKindFour(struct item *it)
{
    int kind;

    if (ITEM_INFO(it)->type != 2)
        return 0;
    if ((kind = ITEM_KIND(it)) < 0)
        return 0;
    if (lbl_00BAC2A8[kind].type != 4)
        return 0;
    return 1;
}

void ProcessEffects(void)
{
    int newmat;
    float damage;
    float dtime;
    float zuv2d[3];
    float dir[3];
    int water_snd;
    float trad;
    float colp[4];
    int powner;
    float rad;
    float dist;
    float health;
    float p1[3];
    int kill_flag;
    float hitdtime;
    float mat[4][4];
    float tmat[4][4];
    float p2[3];
    struct player *ownp;
    int i;
    int explode;
    int super;
    float timeleft;
    float dmgfrac;
    int oldhitcount;
    struct effect *e;
    struct player *p;
    struct enemy *en;
    struct crit_inst *cr;
    struct item *it;
    struct worldobj *w;
    int j;
    int n;
    int r;
    int fx;
    int skip;
    int estate;
    int destroyed;
    short ety;
    unsigned int dflags;
    unsigned int wflags;
    float frac;
    float lfrac;
    float dot;
    float cone;
    float fy;
    float *pos;
    struct animinfo *ai;

    if (paused | help)
        return;
    for (i = 0; i < NumEffects; i++) {
        e = &Effects[i];
        if (e->life <= 0.0 || !e->node)
            continue;
        kill_flag = 0;
        water_snd = 0;
        newmat = 0;
        GetWorldMat(e->node, mat, 0);
        p1[0] = mat[3][0];
        p1[1] = mat[3][1];
        p1[2] = mat[3][2];
        if ((e->flags & 0x40000000) && e->target) {
            GetWorldMat(e->target, tmat, 0);
            dir[0] = tmat[3][0] - mat[3][0];
            dir[1] = tmat[3][1] - mat[3][1];
            dir[2] = tmat[3][2] - mat[3][2];
            NormalVector(dir);
            newmat = 1;
            e->vel[0] = dir[0] * e->grav;
            e->vel[1] = dir[1] * e->grav;
            e->vel[2] = dir[2] * e->grav;
            p2[0] = p1[0] + e->vel[0] * SPF;
            p2[1] = p1[1] + e->vel[1] * SPF;
            p2[2] = p1[2] + e->vel[2] * SPF;
        } else if ((e->flags & 0x4000) && (e->flags & 0x8000)) {
            p2[0] = mat[3][0];
            p2[1] = mat[3][1];
            p2[2] = mat[3][2];
        } else {
            if (e->vel[0] != 0 || e->vel[1] != 0 || e->vel[2] != 0) {
                newmat = 1;
                p2[0] = mat[3][0] + SPF * e->vel[0];
                p2[1] = mat[3][1] + SPF * e->vel[1];
                p2[2] = mat[3][2] + SPF * e->vel[2];
            } else {
                p2[0] = mat[3][0];
                p2[1] = mat[3][1];
                p2[2] = mat[3][2];
            }
            e->vel[0] -= SPF * e->dragx;
            e->vel[1] -= SPF * e->grav;
            e->vel[2] -= SPF * e->dragz;
        }
        if (newmat && p2[1] + e->size * 2 < lbl_00BD4B94 - 25.0) {
            e->type = 0;
            DeleteEffect(i, 1);
            continue;
        }
        if (e->flags & 0x20000) {
            CreateDirMatrix(mat, e->vel, lbl_00BEB604);
            newmat = 1;
        } else {
            if (e->rot[0] != 0) {
                PitchMat3(-(SPF * e->rot[0]), mat);
                newmat = 1;
            }
            if (e->rot[1] != 0) {
                YawMat3(SPF * e->rot[1], mat);
                newmat = 1;
            }
            if (e->rot[2] != 0) {
                RollMat3(SPF * e->rot[2], mat);
                newmat = 1;
            }
        }

        timeleft = e->life - ATime;
        if (e->flags & 0x20) {
            if (e->flags & 0x10) {
                explode = 2;
                dtime = (timeleft > 1.0) ? 1.0 : timeleft;
            } else {
                dtime = timeleft + 0.066667;
                explode = 1;
            }
        } else if (e->hold > 0) {
            explode = 4;
            dtime = 0;
        } else {
            explode = 0;
            dtime = 0.25f;
        }
        super = e->dmgflags & 0x100000;
        if (e->hitfx > 0 && EffectHeaders[e->hitfx].hdr && !(e->flags & 0x20) && !super) {
            float dt = ATREEHDR_SEQ(EffectHeaders[e->hitfx].hdr)->numframes;

            if (dt > 0.0)
                dtime = dt * 0.0333333333;
        }
        if (e->flags & 0x800000)
            hitdtime = 0;
        else if (super)
            hitdtime = dtime + 3.0;
        else if ((e->flags & 0x20) && dtime < 1.0)
            hitdtime = 1.0f;
        else if (dtime < 0.2)
            hitdtime = 0.2f;
        else
            hitdtime = dtime;

        if (explode == 2 || explode == 4) {
            rad = e->exprad;
            dmgfrac = 1.0f;
            lfrac = 1.0f;
        } else if (explode) {
            float maxtime;
            float fadein = e->fadein;

            maxtime = e->duration - fadein;
            if (timeleft > maxtime)
                frac = 0;
            else if (maxtime <= 0.0333333333)
                frac = 1.0f;
            else
                frac = timeleft / maxtime;
            if (frac > 0.33) {
                rad = (1.0 - frac + 0.33) * e->exprad;
                dmgfrac = (frac - 0.33) * 1.5;
            } else {
                rad = 0;
                dmgfrac = 0;
            }
            if (maxtime <= 0.0333333333)
                lfrac = 1.0f;
            else if (timeleft < maxtime) {
                lfrac = 1.0 - timeleft / maxtime;
                if (lfrac < 0.5)
                    lfrac = lfrac * 2;
                else
                    lfrac = (1.0 - lfrac) * 2;
            } else
                lfrac = 0;
        } else {
            rad = e->size;
            dmgfrac = 1.0f;
            lfrac = 1.0f;
        }
        damage = dmgfrac * e->damage;
        if (e->light > 0) {
            colp[0] = p2[0];
            colp[1] = p2[1] + 1.0;
            colp[2] = p2[2];
            MBPosLightNew(colp, e->color, lfrac * e->light * lbl_001277BC, lbl_001277C0);
        }
        if (e->dmgnode)
            DmgFxUpdate(i, rad);
        if (e->fade > 0.0 && e->hitfx <= 0 && timeleft < e->fade)
            MBTreeSetAlpha(e->node, (1.0 - timeleft / e->fade) * 255.0, 1);
        if (e->flags & 0x8410000)
            MBTreeClearFlags(e->node, 8, 0);
        if (e->flags & 0x8000000) {
            if (e->duration - timeleft < 1.0 / e->duration) {
                float dt = (e->duration - timeleft) * e->duration * 0.99 + 0.01;

                MBTreeSetFlags(e->node, 8, 0);
                e->node->scale[2] = e->node->scale[1] = e->node->scale[0] = dt;
            }
        } else if (e->flags & 0x10000) {
            if (e->duration - timeleft < 0.1) {
                float dt = (e->duration - timeleft) * 5.0 + 0.5;

                MBTreeSetFlags(e->node, 8, 0);
                e->node->scale[2] = e->node->scale[1] = e->node->scale[0] = dt;
            }
        }
        if ((e->flags & 0x400000) && !e->hitfx && timeleft < 0.2) {
            float dt = timeleft * 5.0 + 0.001;

            MBTreeSetFlags(e->node, 8, 0);
            e->node->scale[2] = e->node->scale[1] = e->node->scale[0] = dt;
        }
        if (e->poly)
            UpdateFXStreak(e, p2);
        zuv2d[0] = mat[2][0];
        zuv2d[1] = mat[2][1];
        zuv2d[2] = mat[2][2];
        NormalVector2D(zuv2d);
        powner = e->owner;
        if (powner >= 0 && powner <= 4)
            ownp = &players[powner - 1];
        else {
            powner = 0;
            ownp = 0;
        }
        oldhitcount = e->hitcount;

        /* Players. */
        if (e->flags & 1) {
            if (explode) {
                if (rad > 0.0 && !(e->flags & 0x200)) {
                    dflags = e->dmgflags;
                    if (damage < 5)
                        dflags = (dflags & ~0x170) | 0x1000000;
                    for (j = 0; j < 4; j++) {
                        p = &players[j];
                        if (p->state != 1)
                            continue;
                        if (Time < p->fxhittime)
                            continue;
                        if (p->index == e->owner - 1)
                            continue;
                        pos = p->objgrp.coll_pos;
                        dir[0] = pos[0] - p2[0];
                        dir[1] = pos[1] - p2[1];
                        dir[2] = pos[2] - p2[2];
                        if (fabs(dir[1]) > rad + p->hht)
                            continue;
                        dist = NormalVector2D(dir);
                        trad = rad + p->rad;
                        if (dist > trad)
                            continue;
                        if (dist > 10.0 && ItemLineCollide(p2, pos, pos, 0.1f, 1) >= 0)
                            continue;
                        if (e->cone > -1.0) {
                            dot = zuv2d[2] * dir[2] + zuv2d[0] * dir[0];
                            cone = e->cone;
                            if (dist < trad * 0.3)
                                cone *= 0.85;
                            if (dot < cone)
                                continue;
                        }
                        dir[0] *= 0.25;
                        dir[1] = 0;
                        dir[2] *= 0.25;
                        damage_player(p->index, damage, 1, dflags, dir);
                        if (e->owner >= 0x1000)
                            CritterDamagedPlayer(p->index, e->owner & 0xfff, damage);
                        if (e->dmgflags & 0x800)
                            p->fxhittime = Time + 0.5;
                        else if (damage > 2)
                            p->fxhittime = Time + dtime;
                    }
                }
            } else {
                trad = rad;
                if (e->flags & 0x200)
                    trad = 0.01f;
                p = MissileCollidePlayer(p1, p2, colp, trad);
                if (p) {
                    if (p->index != e->owner - 1) {
                        if (!(e->flags & 0x200)) {
                            if (p->atts.armortype & 0x1020000) {
                                AudioWeaponReflect(0, colp);
                                e->vel[0] *= -1.0;
                                e->flags = (e->flags & ~0xc00) | 8;
                                e->vel[1] *= -1.0;
                                e->vel[2] *= -1.0;
                                newmat = 1;
                                p2[0] += e->vel[0] * SPF;
                                p2[1] += e->vel[1] * SPF;
                                p2[2] += e->vel[2] * SPF;
                                if (e->flags & 0x20000) {
                                    CreateDirMatrix(mat, e->vel, lbl_00BEB604);
                                    newmat = 1;
                                }
                                if (e->life > ATime + 10.0)
                                    e->life = ATime + 10.0;
                                else
                                    e->life -= 1.0;
                                if (e->damage > 15)
                                    e->damage = 15;
                            } else {
                                dir[0] = e->vel[0];
                                dir[1] = e->vel[1];
                                dir[2] = e->vel[2];
                                NormalVector(dir);
                                if (Time >= p->fxhittime) {
                                    if (e->flags & 0x2000)
                                        r = damage_player(p->index, 0, 0, e->dmgflags | 0x80, dir);
                                    else
                                        r = damage_player(p->index, damage, 1, e->dmgflags, dir);
                                    if (e->owner >= 0x1000)
                                        CritterDamagedPlayer(p->index, e->owner & 0xfff, damage);
                                    if (damage > 2) {
                                        if (ownp && super && dtime < 1.0)
                                            dtime = 1.0f;
                                        p->fxhittime = Time + dtime;
                                    }
                                } else
                                    r = 0;
                                if (super && (e->dmgflags & 0x200000) && e->hitfx >= 0 && damage > 2) {
                                    fx = StartFXSub(e->hitfx, p->objgrp.attn_pos, 0, 0, 0x880);
                                    if (e->flags & 0x300000)
                                        PlaceEffectOnFloor(fx, 0);
                                    e->dmgflags &= ~0x100000;
                                } else if (!super) {
                                    p2[0] = colp[0];
                                    p2[1] = colp[1];
                                    p2[2] = colp[2];
                                    newmat = 1;
                                }
                                kill_flag = (r != 0) + 2;
                            }
                        } else if (e->duration - timeleft > 0.1)
                            kill_flag = -1;
                    } else if (e->duration - timeleft > 0.2)
                        kill_flag = -1;
                }
                if (super)
                    kill_flag = 0;
            }
        }

        /* Enemies. */
        if (!kill_flag && (e->flags & 8)) {
            if (explode) {
                if (rad > 0.0 && !(e->flags & 0x400)) {
                    StartEnemyGrid(p2, rad);
                    for (n = NextGridEnemy(); n >= 0; n = NextGridEnemy()) {
                        en = &enemies[n];
                        if (en->state != 1 && en->state != 6)
                            continue;
                        if (en->state == 6 && (e->flags & 0x100))
                            continue;
                        if (!(e->flags & 0x1000000) && Time < en->fxhittime[powner])
                            continue;
                        dir[0] = en->objgrp.coll_pos[0] - p2[0];
                        dir[1] = en->objgrp.coll_pos[1] - p2[1];
                        dir[2] = en->objgrp.coll_pos[2] - p2[2];
                        dist = NormalVector2D(dir);
                        trad = rad + en->rad;
                        if (dist > trad)
                            continue;
                        if (e->cone > -1.0) {
                            dot = zuv2d[2] * dir[2] + zuv2d[0] * dir[0];
                            cone = e->cone;
                            if (dist < trad * 0.2)
                                cone *= 0.85;
                            if (dot < cone)
                                continue;
                        }
                        e->hitcount++;
                        estate = en->state;
                        if (en->health <= 0.0)
                            estate = 0;
                        r = damage_enemy(en, damage, powner - 1, e->dmgflags, 0, dir, 2);
                        if (r < 0)
                            continue;
                        if (damage > 2 && !(e->flags & 0x800000))
                            en->fxhittime[powner] = Time + hitdtime;
                        en->fxhitidx = i;
                        if (powner > 0)
                            PlayerDamagedEnemy(ownp, en, estate, r, 0);
                        if (e->hitfx >= 0)
                            StartFXSub(e->hitfx, en->objgrp.attn_pos, 0, 0, 0x880);
                    }
                }
            } else {
                int check;
                int estate;

                check = !(e->flags & 0x1000000);
                for (n = MissileCollideEnemy(p1, p2, colp, rad, powner, check, 0); n >= 0;
                     n = MissileCollideEnemy(p1, p2, colp, rad, powner, check, n + 1)) {
                    en = &enemies[n];
                    if (!(e->flags & 0x400)) {
                        dir[0] = e->vel[0];
                        dir[1] = e->vel[1];
                        dir[2] = e->vel[2];
                        e->hitcount++;
                        NormalVector(dir);
                        estate = en->state;
                        if (en->health <= 0.0)
                            estate = 0;
                        r = damage_enemy(en, damage, powner - 1, e->dmgflags, colp, dir, 2);
                        if (r >= 0) {
                            if (damage > 2 && !(e->flags & 0x800000)) {
                                en->fxhittime[powner] = Time + hitdtime;
                                e->flags &= ~0x1000000;
                            }
                            if (powner > 0)
                                PlayerDamagedEnemy(ownp, en, estate, r, 0);
                            kill_flag = (r != 0) + 2;
                        } else
                            kill_flag = 2;
                        if (!super) {
                            p2[0] = colp[0];
                            p2[1] = colp[1];
                            p2[2] = colp[2];
                            newmat = 1;
                        }
                    } else if (e->duration - timeleft > 0.0667)
                        kill_flag = -1;
                    if (!super)
                        break;
                }
                if (super)
                    kill_flag = 0;
            }
        }

        /* Critters. */
        if (!kill_flag && (e->flags & 8) && lbl_00BEAB60) {
            if (explode) {
                if (rad > 0.0 && !(e->flags & 0x400)) {
                    CritterCollideStart(p2, rad, 0);
                    for (cr = CritterExpCollide(p2, rad, zuv2d, e->cone, dir, e->id, hitdtime);
                         cr;
                         cr = CritterExpCollide(p2, rad, zuv2d, e->cone, dir, e->id, hitdtime)) {
                        CritterSetFxHitTime(cr, e->id, hitdtime);
                        if (cr->type->desc->etype == 4 && (e->flags & 0x800))
                            continue;
                        e->hitcount++;
                        if (CritterDamage(cr, damage, powner - 1, e->dmgflags, 0, dir, 2) >= 0
                            && e->hitfx >= 0)
                            StartFXSub(e->hitfx, cr->objgrp.attn_pos, 0, 0, 0x880);
                    }
                }
            } else {
                CritterCollideStart(p2, rad, 0);
                cr = CritterLineCollide(p1, p2, colp, rad, e->id, hitdtime, 0);
                if (cr) {
                    CritterSetFxHitTime(cr, e->id, hitdtime);
                    ety = cr->type->desc->etype;
                    if (ety == 4)
                        super = 0;
                    if (!(e->flags & 0x400) && !(ety == 4 && (e->flags & 0x800))) {
                        dir[0] = e->vel[0];
                        dir[1] = e->vel[1];
                        dir[2] = e->vel[2];
                        e->hitcount++;
                        NormalVector(dir);
                        r = CritterDamage(cr, damage, powner - 1, e->dmgflags, colp, dir, 2);
                        if (r >= 0)
                            kill_flag = (r != 0) + 2;
                        else
                            kill_flag = 2;
                        if (!super) {
                            p2[0] = colp[0];
                            p2[1] = colp[1];
                            p2[2] = colp[2];
                            newmat = 1;
                        }
                        if (lbl_00BD4B20 == 2 || lbl_00BD4B20 == 3) {
                            switch (BossType) {
                            case 0x22:
                                cr->freezetex = MBOX_FindTexture_Sub(lbl_001277C4, 0, lbl_00BD4908,
                                                                  lbl_00BD4908, 1);
                                cr->freezetime = 0x4b0;
                                lbl_00BD4B20 = 4;
                                break;
                            case 0x24: {
                                float tpos[3];

                                cr->blindtime = 0x708;
                                tpos[0] = 0;
                                tpos[1] = 6.0f;
                                tpos[2] = 0;
                                fx = StartFXSub(0x5a, tpos, 28.0f, 0, 0x400880);
                                SfxSetParent(fx, cr->root);
                                QuestWallSfx = fx;
                                lbl_00BD4B20 = 4;
                                break;
                            }
                            case 0x26:
                                MBSetObject(cr->eyenode->child, MBOX_FindObject(lbl_001277D0));
                                cr->blindtime = 0x4650;
                                break;
                            }
                            AudioLegendItem(3, p2);
                            if (kill_flag < 2)
                                kill_flag = 2;
                        }
                        if (lbl_00BD4B20 == 5 && BossType == 0x23)
                            lbl_00BD4B20 = 6;
                    } else if (e->duration - timeleft > 0.0667)
                        kill_flag = -1;
                }
                if (super)
                    kill_flag = 0;
            }
        }

        /* Items. */
        if (!kill_flag && (e->flags & 2)) {
            if (explode) {
                float exprad = rad;

                if (e->dmgflags & 0x400) {
                    exprad = rad - 1.5;
                    if (exprad < 0)
                        exprad = 0;
                }
                if (exprad > 0.0) {
                    StartItemGrid(p2, exprad);
                    for (n = NextGridItem(); n >= 0; n = NextGridItem()) {
                        it = &Items[n];
                        if (!IsKindFour(it)) {
                            skip = SfxSkipItem(e->flags, it, e->dmgflags);
                            if (skip == 1)
                                continue;
                        } else
                            skip = 0;
                        if (!(e->flags & 0x1000000) && Time < it->fxhittime)
                            continue;
                        dir[0] = it->objgrp.coll_pos[0] - p2[0];
                        dir[1] = it->objgrp.coll_pos[1] - p2[1];
                        dir[2] = it->objgrp.coll_pos[2] - p2[2];
                        dist = NormalVector2D(dir);
                        trad = exprad + ITEM_INFO(it)->colrad;
                        if (dist > trad)
                            continue;
                        if (e->cone > -1.0) {
                            dot = zuv2d[2] * dir[2] + zuv2d[0] * dir[0];
                            cone = e->cone;
                            if (dist < trad * 0.2)
                                cone *= 0.85;
                            if (dot < cone)
                                continue;
                        }
                        if (ItemCollSub(it, p1, p2, colp, exprad, exprad) >= 0.0) {
                            if ((e->dmgflags & 0x800000) && powner > 0)
                                HealItem(it, &players[powner - 1], dmgfrac);
                            if (!skip) {
                                e->hitcount++;
                                health = DamageItem(it, damage, e->dmgflags, powner - 1);
                                destroyed = health == 0.0;
                                if (health >= 0 && powner > 0)
                                    PlayerDamagedItem(&players[powner - 1], it, destroyed);
                                if (damage > 2 && !(e->flags & 0x800000))
                                    it->fxhittime = Time + dtime;
                            }
                        }
                    }
                }
            } else {
                it = WeaponItemCollide(p1, p2, colp, rad, 1, powner - 1);
                if (it) {
                    skip = SfxSkipItem(e->flags, it, e->dmgflags);
                    if (!(e->dmgflags & 0x800) && !skip) {
                        if (!super) {
                            p2[0] = colp[0];
                            p2[1] = colp[1];
                            p2[2] = colp[2];
                            newmat = 1;
                        }
                        e->hitcount++;
                        health = DamageItem(it, damage, e->dmgflags, powner - 1);
                        destroyed = health == 0.0;
                        if (health >= 0 && powner > 0)
                            PlayerDamagedItem(&players[powner - 1], it, destroyed);
                        if (damage > 2 && !(e->flags & 0x800000))
                            it->fxhittime = Time + dtime;
                        if (health < -1.0)
                            kill_flag = -1;
                        else if (health < 0.0)
                            kill_flag = 1;
                        else
                            kill_flag = (destroyed != 0) + 2;
                    } else
                        kill_flag = 1;
                    if (super) {
                        if (ITEM_INFO(it)->type == 10 && ITEM_KIND(it) == 0x29 && it->health > 0)
                            e->hitfx = -1;
                        else
                            kill_flag = 0;
                    }
                }
            }
        }

        /* Walls. */
        if (!kill_flag && (e->flags & 4)) {
            w = WeaponWallCollide(p1, p2, colp, rad * 0.5);
            if (w) {
                wflags = WorldObjGetAllFlags(w);
                if (lbl_00BAC064)
                    water_snd = 1;
                p2[0] = colp[0];
                p2[1] = colp[1];
                p2[2] = colp[2];
                newmat = 1;
                if (w->flags & 4)
                    p2[1] = colp[1] + 2.0;
                if ((wflags & 0xf0000) == 0x40000 || (wflags & 0xf0000) == 0x50000)
                    WorldObjectExplode(w, colp);
                if (e->dmgflags & 0x200000) {
                    if (e->sound2 && powner > 0)
                        AudioWeaponReflect(0, colp);
                    ReflectVector(e->vel, lbl_00BAC090, e->vel);
                    if (e->vel[1] > 0.0)
                        e->vel[1] *= 0.4;
                    if (e->flags & 0x20000) {
                        CreateDirMatrix(mat, e->vel, lbl_00BEB604);
                        newmat = 1;
                    }
                    if (e->life > ATime + 10.0)
                        e->life = ATime + 10.0;
                    else
                        e->life -= 1.0;
                } else
                    kill_flag = 1;
            }
        }

        /* The floor. */
        if (!kill_flag && (e->flags & 0x40) && e->vel[1] < 0.1) {
            fy = FloorPos(p2, lbl_00BD4B94, rad, 0) + 0.1;
            if (p2[1] - fy < 0.1) {
                p2[1] = fy;
                e->vel[0] = 0;
                e->vel[1] = 0;
                e->vel[2] = 0;
                newmat = 1;
                e->grav = 0;
            }
        }

        if (e->exprad > 0.0 && !(e->flags & 0x4020) && ATime >= e->life - 0.0667) {
            if (e->flags & 0x10000000) {
                int c1, c2;
                struct mbnode *node;

                c1 = RandInt(6);
                c2 = RandInt(6);
                n = e->hitcount - (e->hitcount >> 2) + RandInt(e->hitcount >> 1);
                Random(0.5f);
                node = MBNewNode(lbl_00BAE764, mat, 1);
                MBPsysFirework(0, node, e->exprad, 0, n, fw_color[c1], fw_color[c2],
                               0xff000000, 0.01f, 0.2f, 0.1f);
                kill_flag = -2;
            } else
                kill_flag = 1;
        }
        if (super && (e->dmgflags & 0x2000000) && e->hitcount > oldhitcount) {
            e->damage *= 0.5;
            if (e->damage < 1.0)
                e->dmgflags &= ~0x100000;
        }
        if (kill_flag == -1 && e->hitfx > 0 && e->exprad > 0)
            kill_flag = 1;
        if (!(e->expire > 0.0 && ATime < e->expire)) {
            if (kill_flag < 0) {
                e->life = ATime;
                e->atree.animinfo.repeat = 0;
            } else if (kill_flag) {
                if (water_snd)
                    AudioSplash(colp);
                else if (kill_flag == 1) {
                    if (e->sound2)
                        AudioEffect(e->sound2, colp);
                } else if (e->sound)
                    AudioEffect(e->sound, colp);
                fx = e->hitfx;
                if (fx <= 0 && kill_flag == 1) {
                    fx = WallHitEffects[e->dmgflags & 0xf];
                    e->flags &= ~0xf;
                }
                if (fx > 0 && fx < 0xda) {
                    r = 0;
                    if (e->exprad > 0.0)
                        r = 0x880;
                    ChangeEffect(i, fx, r);
                    ZeroEffect(i);
                    GetWorldMat(e->node, mat, 0);
                    if (e->scale != 1.0) {
                        MBTreeSetFlags(e->node, 8, 0);
                        e->node->scale[0] = e->scale;
                        e->node->scale[1] = e->scale;
                        e->node->scale[2] = e->scale;
                    }
                    if ((e->dmgflags & 0x4000000) && e->hold == 0.0)
                        e->hold = 20.0f;
                    if (e->hold > 0.0) {
                        e->atree.animinfo.repeat = 0;
                        e->life = ATime + e->hold;
                        e->flags = (e->flags & ~0x1820406) | 0x100000;
                        e->duration = e->life - ATime;
                    } else {
                        e->life = (float)e->atree.animinfo.seqheader->framerate
                                  * e->atree.animinfo.seqheader->numframes * 0.00111111 + ATime;
                        e->duration = e->life - ATime;
                        ai = &e->atree.animinfo;
                        ai->repeat = 0;
                        if (e->exprad > 0.0) {
                            e->flags &= ~0x9830404;
                            if (!(e->dmgflags & 0x200))
                                e->flags &= ~2;
                            e->flags |= 0x28;
                            if (powner)
                                e->flags |= 1;
                            if (e->dmgnode) {
                                MBRemoveNode(e->dmgnode, 1);
                                DmgFxAdd(i);
                            }
                        } else
                            e->flags &= ~0xf;
                    }
                    if (e->flags & 0x300000) {
                        mat[3][0] = p2[0];
                        mat[3][1] = p2[1];
                        mat[3][2] = p2[2];
                        PlaceEffectOnFloor(i, mat);
                        newmat = 1;
                        p2[0] = mat[3][0];
                        p2[1] = mat[3][1];
                        p2[2] = mat[3][2];
                    }
                    if (e->flags & 0x4000000) {
                        BossGenerateEnemy(mat);
                        e->flags = (e->flags & ~0x4000000) | 0x400;
                    }
                } else {
                    e->life = ATime;
                    e->atree.animinfo.repeat = 0;
                }
            }
        }

        if (ATime >= e->life - 0.03332 && !(e->flags & 0x80000)) {
            n = e->morphA;
            if ((e->flags & 0x4000) && n > 0 && n < 0xda) {
                ChangeEffect(i, n, 0);
                if (e->morphtime > 0.0)
                    e->life = ATime + e->morphtime;
                else
                    e->life = (float)e->atree.animinfo.seqheader->framerate
                              * e->atree.animinfo.seqheader->numframes * 0.00111111 + ATime;
                e->duration = e->life - ATime;
                if (e->morphB > 0) {
                    e->morphA = e->morphB;
                    e->morphB = 0;
                    e->morphtime = 0;
                } else {
                    e->flags &= ~0x4000;
                    e->exprad = 0;
                }
                e->atree.animinfo.repeat = 1;
            } else {
                if (e->flags & 0x2000000)
                    AddItem(3, 0, lbl_001277E0, mat);
                if (e->flags & 0x4000000)
                    BossGenerateEnemy(mat);
                it = e->item;
                if (it) {
                    it->minoff = 0;
                    MBTreeClearFlags(it->objgrp.node, 2, 0);
                    if (it->info->type == 1)
                        ITEM_TIMER(it) = 10;
                    it->objgrp.worldmat[3][0] = mat[3][0];
                    it->objgrp.worldmat[3][1] = mat[3][1];
                    it->objgrp.worldmat[3][2] = mat[3][2];
                    PlaceItem(it);
                }
                DeleteEffect(i, 1);
                continue;
            }
        }
        if (e->atree.root)
            AnimateATree(&e->atree, 0, 0);
        if (newmat) {
            mat[3][0] = p2[0];
            mat[3][1] = p2[1];
            mat[3][2] = p2[2];
            CopyMat4(mat, e->node->mat);
            UnparentMatrix(e->node->mat, e->node->parent);
        }
    }
}
