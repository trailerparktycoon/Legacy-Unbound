/* code\game\items.c: the register-argument statics and their callers, as one
 * source the items units from .21.c on include, each keeping the functions in
 * its .text range (cc.py drops the copies of the others). Compiling the
 * statics with their callers gives them the PDB's conventions (AtreeMatchAnyHeader
 * takes desc in esi, ItemFindMBObjectL1 ebx, GetActiveTime and show_item eax,
 * ItemGenDesc edi and esi, SetItemGeo esi, ecx and eax, SetSafeRock eax,
 * SkipItem edx, ReplaceItemAtreeHeader edi, ReplaceItemAtree edi, ecx and
 * eax, find_closest_item's type edi, ActivateNearestEnemy ecx); statics.txt
 * exports them all, since asm and the other units call them. SetItem is
 * here in full (.30.c, listed in nonmatching.txt: one compare differs).
 * OnWobj, generate_now (auto_inline off), did_generate, generate_single,
 * place_logic13-14 and distance_to_closest_player are in .31.c to .33.c;
 * place_logic12 is in .47.c (listed in nonmatching.txt: the angle store is
 * scheduled before the first argument push, not after it). ProcessItemWobjs
 * is in .48.c (listed in nonmatching.txt: a stack slot and one cross-jumped
 * tail differ). ProcessEnemyItem is in .49.c (listed in nonmatching.txt:
 * one fst is scheduled after the compare it feeds). ProcessItems is in full at the end (.34.c,
 * listed in nonmatching.txt: a few register and x87 choices differ; see
 * docs/matching.md). DamageItem is in full (.46.c, listed in nonmatching.txt:
 * register choices differ). InitItemInfoData is in no unit, so cc.py drops it.
 * The rest of items.c is in items.c to items.20.c. */
#include "shared/gdl_static.h"
#include <string.h>
#include "game/items.h"
#include "game/atree.h"
#include "shared/mb_node.h"
#include "shared/world.h"
#include "shared/enemy.h"
#include "shared/gamedefs.h"
#include "shared/player.h"
#include "shared/gauntworld.h"
#include "game/menu.h"
#include "game/camera.h"

#define printf ((void (*)())AudioEndGame)

/* Communal globals (address names; see items.c). */
extern struct atreelist *lbl_00BD4880;   /* world item models */
extern struct atreelist *lbl_00BD487C;   /* level item models */
extern struct atreelist *lbl_00BD12C4;   /* powerup models */
extern struct atreelist *lbl_00BDAF80[45]; /* enemy models */
extern struct mbnode *lbl_00BD492C;      /* item parent node */
extern unsigned int lbl_00BD4928;        /* RandItemIdx seed */
extern int lbl_00BD12B8;                 /* item table size */
extern int lbl_00BD4924;                 /* item world objects in use */
extern int lbl_00BD4AD8;                 /* coins needed to unlock a secret class */
extern struct iteminfo_row *lbl_00BD1388; /* the type 2 subtype 0x2F info */
extern struct atreeheader *lbl_00BD48D8;
extern struct atreeheader *lbl_00BD13B4;
extern struct atreeheader *lbl_00BD4900;
extern struct mbnode *lbl_00BD13A0[4];
extern struct mbnode *lbl_00BD48E0[4];
extern struct atree lbl_00BD49A0[4];
extern struct mbnode *lbl_00BD4930[4];
extern struct item *lbl_00BD4980[4];   /* each player's carried item (player.15b.c) */
extern int lbl_00BD4910[4];

extern struct worldobj *item_wobjs[0x96];
extern float item_wobj_snd[0x96];
extern float item_wobj_starty[0x96];
extern float item_wobj_endy[0x96];
extern float item_wobj_y[0x96];
extern float item_wobj_inity[0x96];

extern char lbl_0011E430[];
extern char lbl_0011E438[];
extern char lbl_0011E444[];
extern char lbl_0011E44C[];
extern char lbl_0011E528[];              /* first object name suffix */
extern char lbl_0011E52C[];              /* second object name suffix */
extern char lbl_0011E534[];              /* the generic description */
extern char lbl_0011E53C[];              /* generated description format */
extern char lbl_0011E54C[];              /* enemy generator description format */
extern char lbl_0011E558[];              /* item world object without node */
extern char lbl_0011E574[];              /* item world object type clash */
extern char lbl_0011E5A4[];              /* too many item world objects */
extern char lbl_0011E5F0[];              /* item object not found */
extern char lbl_0011E7E8[];              /* safe rock object name format */
extern char lbl_0011E9D0[];              /* DamageItem model names */
extern char lbl_0011E9D8[];
extern char lbl_0011E9E0[];
extern char lbl_0011E9EC[];
extern char lbl_0011E9F8[];
extern char lbl_0011EA00[];
extern char lbl_0011EA0C[];
extern char lbl_0011EA18[];
extern char lbl_0011EA20[];
extern char lbl_0011EA28[];              /* HealItem model names */
extern char lbl_0011EA30[];
extern char lbl_0011EA38[];
extern char lbl_0011EA44[];
extern char lbl_0011EA54[];
extern char lbl_0011EA5C[];
extern char lbl_0011EA64[];
extern char lbl_0011EA6C[];
extern char lbl_0011EA78[];
extern char lbl_0011EA80[];
extern char lbl_0011EA90[];              /* healed model name format */
extern char tbuf_00136210[0x20];
extern int lbl_00BD4C00;                 /* the current world */
#define CurWorld lbl_00BD4C00
extern int lbl_00136240;                 /* all exits open */
#define lbl_00BD4D48 (Options.testai)   /* Options.testai (0xBD4D48) */
extern int lbl_0011D308[];               /* enemy type default generator kinds */
extern float lbl_00BD4870[3];
extern struct item *lbl_00BD48DC;
extern struct item *lbl_00BD4AE8;        /* the level's legend item */
extern int lbl_00BD4AEC;                 /* world item model index */
extern int crystal_order[8];
extern int gen_maxenemies[3];
extern int gen_mininterval[3];
extern int TowerNewPlayer;
extern int WorldHasGates;
extern char lbl_0011E604[];
extern char lbl_0011E60C[];
extern char lbl_0011E628[];
extern char lbl_0011E634[];
extern char lbl_0011E640[];
extern char lbl_0011E64C[];
extern char lbl_0011E65C[];
extern char lbl_0011E66C[];
extern char lbl_0011E688[];
extern char lbl_0011E6B0[];
extern char lbl_0011E6B4[];
extern char lbl_0011E6E0[];
extern char lbl_0011E6E4[];
extern char lbl_0011E6E8[];
extern char lbl_0011E6F0[];

extern float unitmat[4][4];
extern volatile unsigned int vb_counter;
extern int vb_elapsed;

void AudioEndGame(void);
void FatalErrorC(const char *str, unsigned int color);
int sprintf(char *buf, const char *fmt, ...);
int RandInt(int max);
char *EnemyTypePrefix(int type);
void *AllocMem(int amount);
void SetPlayerVars(void);
float fqdist(float x, float z);
void StartItemGrid(float *pos, float rad);
int NextGridItem(void);
struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn);
struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *name, unsigned int mbflags);
void AtreeDelete(struct atree *atree);
int AnimateATree(struct atree *atree, int nextseq, int interrupt);
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent, unsigned int flags);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
struct mbnode *MBNewObject(int mbidx, float (*mat)[4], struct mbnode *parent, unsigned int flags);
void MBSetObject(struct mbnode *node, int mbidx);
void MBNodeSetParent(struct mbnode *node, struct mbnode *newparent);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
void StartFXNoLoop(int fx, float *pos);
float ItemCollSub(struct item *item, float *startp, float *endp, float *colp,
                  float rad, float hht);
int EnemyItemCollision(int num, struct item *item);
struct item *NewItem(struct iteminst *inst, float *pos, float *pyr);
void PlaceItem(struct item *item);
void MatchTransporters(void);
int FindInfoIndex(int type, int subtype, char *desc);
void DeleteItem(struct item *item, int delchest);
void StartHealFx(float (*mat)[4], int fx);
void NewHelp(int num, int pnum, float *pos);
float DamageItem(struct item *item, float damage, int dmgtype, int player);
int Round(float x);
void start_magic(int num, float *pos, float rangemod, int dmgtype, int type);
void StartFXMat(int fxtype, float (*mat)[4]);
int EnemyDescType(char *desc);
void OpenChest(struct item *item, struct player *pp);
void StartGenHitFx(float (*mat)[4], int type, int die);
void StartExplosion(float (*mat)[4], float amt, int type);
int AddItemHitCol(float *pos, int type, int kill);
void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree);
void AudioDeathDies(float *pos);
void AudioWoodBarrel(float *pos);
void AudioGeneratorDies(float *pos, int etype);
void AudioGeneratorDamaged(float *pos, int etype);
void AudioBarrelExplode(float *pos);
void AudioPoisonBarrel(float *pos);
void AudioWeaponHitBarrel(float *pos);
void AudioExplodeWall(float *pos, int health);
int AnyPlayerHasAllCrystals(int idx);
void *CritterTypeLoaded(int type, int sub);
int GetEnemyType(int type, int n);
int PlayerWaves(struct player *pp, int wld);
struct worldanim *FindWobjWanim(struct worldobj *wobj);
int FindWave(char *name);
int AudioFindSound(char *name, int a, int b);
void *FindWorldAnimNode(float *pos, float rad);
void CopyMat4(float (*a)[4], float (*b)[4]);
void UpdateObjWorldMat(struct OBJGRP *obj);
void UpdateObjOffsets(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void MBTreeSetZsortAdd(struct mbnode *node, float add, int subtree);
struct anode *AtreeFindMbidxNode(struct anode *anode, int mbidx);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
int toupper(int c);
double atan2(double y, double x);
double fabs(double x);
double sqrt(double x);
#pragma intrinsic(sqrt)
int PlayerSelecting(int idx);
float DistanceToClosestPlayer(float *pos);
int generate_enemy(float *pos, int type, int level, float *dir, float rad, int ai,
                   struct item *genitem, int must);
void CreateYPRMatrix(float (*mat)[4], const float *pyr);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
int trans_enemy(int ii, float *p1);

extern int cam_wait;
extern int paused;
extern int lbl_00BD48F0;
extern int lbl_00BCDEE4;
extern int lbl_00BD4CF0;                 /* start of stage */
extern float SPF;
int AudioElevator(int n, float *pos, int id);
void AudioTrapSwitch(float *pos, int idx);
void AudioBridgeOpen(float *pos);
void AudioBridgeClose(float *pos);
void WorldPsysActivate(struct worldobj *wobj);
void WorldPsysDeActivate(struct worldobj *wobj);
int MBWorldSphereVisible(float *center_w, float radius);
void *CritterNewInst(int etype, int subtype, float (*initmat)[4]);
void MBTreeSetScale(struct mbnode *node, float scalex, float scaley, float scalez);
void CopyMat3(float (*a)[4], float (*b)[4]);
extern float EnemyShrink;
extern char *enemy_names[];
extern char *reason_tab[];
extern int lbl_00BD4BB4;
#define lbl_00BD4D28 (Options.gen_active) /* Options.gen_active (0xBD4D28) */
/* Camera 0's fields, which the original reaches by their own addresses:
 * through the slots, so other builds, where they aren't separate objects and
 * struct CAMERA is bigger, reach the same fields. */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];   /* the camera slots */
#define lbl_00BEB70C (lbl_00BEB5E0[0].attn)   /* the audio listener */
#define lbl_00BEB710 (lbl_00BEB70C[1])
#define lbl_00BEB714 (lbl_00BEB70C[2])
extern char lbl_0011E8A4[];              /* enemy type not loaded */
extern char lbl_0011E8D4[];              /* enemy not generated */

/* PDB enemydata: a placed enemy (shared/item.h). */
#define EDATA(ip) ((struct enemydata *)&(ip)->data)
/* The critter instance fields ProcessEnemyItem sets (critter.c's type). */
#define CRITTER_ITEM(c) (*(struct item **)((char *)(c) + 0xACC))
#define CRITTER_SIGHT(c) (*(float *)((char *)(c) + 0xAD0))

#define PI 3.141592654
#define PI2 6.283185308
#define WRAPANG(a) ((a) > PI ? (a) - PI2 : (a) <= -PI ? (a) + PI2 : (a))

/* PDB gendata: an enemy generator (shared/item.h). */
#define GEN(ip) ((struct gendata *)&(ip)->data)

#include "game/effect.h"
extern struct effect Effects[64];
/* Stack-argument statics still in asm (symbols_manual.txt names them `_Name`). */
void LinkTriggers(void);

/* PDB iteminst, a placed item in the world file (0x3C; params not mapped). */
struct iteminst {
    short index;                             /* 0x00 */
    char minplayers;                         /* 0x02 */
    char flags;                              /* 0x03 */
    short ctriidx;                           /* 0x04 */
    short nctris;                            /* 0x06 */
    char desc[16];                           /* 0x08 */
    float pos[3];                            /* 0x18 */
    float pyr[3];                            /* 0x24 */
    int params[3];                           /* 0x30 */
}; /* 0x3C */

/* item->info as a table row. */
#define INFO(ip) ITEMINFO(ip)

GDL_STATIC struct atreeheader *AtreeMatchAnyHeader(char *desc, int checkene)
{
    struct atreeheader *h = 0;
    int i;

    if (!desc || !*desc)
        return 0;
    if (lbl_00BD4880 && (h = AtreeMatch(lbl_00BD4880, desc, 0)))
        return h;
    if (lbl_00BD12C4 && (h = AtreeMatch(lbl_00BD12C4, desc, 0)))
        return h;
    if (lbl_00BD487C && (h = AtreeMatch(lbl_00BD487C, desc, 0)))
        return h;
    if (checkene) {
        for (i = 0; i < 45; i++)
            if (lbl_00BDAF80[i] && (h = AtreeMatch(lbl_00BDAF80[i], desc, 0)))
                break;
    }
    return h;
}

void InitItemInfoData(void)
{
    struct iteminfo_row *info = (struct iteminfo_row *)WorldInfo.iteminfo;
    int n = WorldInfo.niteminfos;
    int i;

    lbl_00BD1388 = 0;
    lbl_00BD48D8 = 0;
    lbl_00BD13B4 = 0;
    lbl_00BD4900 = 0;
    if (lbl_00BD4880 || lbl_00BD487C || lbl_00BD12C4) {
        for (i = 0; i < n; i++, info++) {
            info->header = AtreeMatchAnyHeader(info->desc, info->type == 3);
            if (info->type == 2 && info->subtype == 0x2F)
                lbl_00BD1388 = info;
        }
        if (lbl_00BD4880) {
            lbl_00BD48D8 = AtreeMatch(lbl_00BD4880, lbl_0011E430, 0);
            lbl_00BD13B4 = AtreeMatch(lbl_00BD12C4, lbl_0011E438, 0);
            lbl_00BD4900 = AtreeMatch(lbl_00BD12C4, lbl_0011E444, 0);
        }
    }
    for (i = 0; i < 4; i++) {
        lbl_00BD13A0[i] = MBNewNode(lbl_00BD492C, 0, 4);
        lbl_00BD48E0[i] = 0;
        lbl_00BD49A0[i].root = 0;
        lbl_00BD4930[i] = MBOX_NewObject(lbl_0011E44C, 0, lbl_00BD492C, 0x4200000);
        MBTreeSetFlags(lbl_00BD4930[i], 1, 0);
        lbl_00BD4930[i]->zmod = -800;
        lbl_00BD4980[i] = 0;
        lbl_00BD4910[i] = 0;
    }
}

GDL_STATIC int ItemFindMBObjectL1(char *tname)
{
    int idx = MBOX_FindObject_Sub(tname, -1, -1, -1);

    if (idx < 0) {
        strcat(tname, lbl_0011E528);
        idx = MBOX_FindObject_Sub(tname, -1, -1, -1);
        if (idx < 0) {
            strcat(tname, lbl_0011E52C);
            idx = MBOX_FindObject_Sub(tname, -1, -1, -1);
        }
    }
    return idx;
}

GDL_STATIC int GetActiveTime(int activetime, int deftime)
{
    if (activetime == 0)
        return deftime;
    if (activetime < 0)
        return RandInt(-activetime) + (-activetime >> 1);
    return activetime;
}

GDL_STATIC void ItemGenDesc(char *desc, struct item *item)
{
    if (stricmp(desc, lbl_0011E534) == 0)
        return;
    if (ITEM_DATA_KIND(item) < -1)
        sprintf(desc, lbl_0011E53C, GEN_LEVEL(item));
    else
        sprintf(desc, lbl_0011E54C, EnemyTypePrefix(ITEM_DATA_KIND(item)), GEN_LEVEL(item));
}

GDL_STATIC int AddItemWobj(struct worldobj *wobj, short triggertypeflags, int starty, int endy, int snd)
{
    float fstarty = starty * 0.1;
    float fendy = endy * 0.1;
    int type = triggertypeflags & 0xFF;
    int old;
    int i;

    if (!wobj->nodeptr) {
        printf(lbl_0011E558, wobj);
        return -1;
    }
    for (i = 0; i < lbl_00BD4924; i++)
        if (item_wobjs[i] == wobj)
            goto found;
    if (++lbl_00BD4924 >= 0x96)
        FatalErrorC(lbl_0011E5A4, 0x800000);
    item_wobjs[i] = wobj;
    item_wobj_inity[i] = wobj->nodeptr->mat[3][1];
    item_wobj_y[i] = fstarty;
    item_wobj_starty[i] = fstarty;
    item_wobj_endy[i] = fendy;
    item_wobj_snd[i] = snd;
    wobj->triggertype = triggertypeflags;
    return i;
found:
    old = (unsigned short)wobj->triggertype & 0xFF;
    if (old != type) {
        if (old >= 0x1B && old <= 0x1D && type >= 0x1B && type <= 0x1D)
            wobj->triggertype = ((unsigned short)wobj->triggertype & 0xFFFFFF1B) | 0x1B;
        else
            printf(lbl_0011E574, wobj, old, type);
    }
    if (item_wobj_starty[i] == 0.0)
        item_wobj_y[i] = item_wobj_starty[i] = fstarty;
    if (item_wobj_endy[i] == 0.0)
        item_wobj_endy[i] = fendy;
    if (item_wobj_snd[i] <= 0.0f)
        item_wobj_snd[i] = snd;
    return -1;
}

GDL_STATIC int show_item(struct item *item)
{
    int n = NumVirtualPlayers;
    int minp = item->minplayers;
    int exact = 0;

    if (game_mode & 0x8000)
        n = 2;
    if (minp > 10) {
        minp -= 10;
        exact = 1;
    }
    if (Options.items > 0) {
        n = Options.items;
        exact = 1;
    }
    if (exact)
        return n == minp;
    return n >= minp;
}

GDL_STATIC void SetItemGeo(struct item *item, struct atreeheader *header, char *name, unsigned int mbflags)
{
    int nodetype = 1;
    int idx;

    if (!name)
        name = INFO(item)->desc;
    if (!header)
        header = INFO(item)->header;
    mbflags |= INFO(item)->mbflags | 0x800;
    if (item->info->type != 2)
        nodetype = 3;
    if (header) {
        item->action = 0;
        item->atree.root = AtreeInit(header, &item->atree, name, mbflags);
        item->atree.animinfo.repeat = 1;
        if (!item->objgrp.node)
            item->objgrp.node = MBNewNode(lbl_00BD492C, unitmat, nodetype);
        else
            item->objgrp.node->type = 1;
        MBNodeSetParent(item->atree.root->node, item->objgrp.node);
        if (item->active & 1)
            item->daction = !(item->active & 4);
        AnimateATree(&item->atree, item->daction, 2);
        return;
    }
    idx = ItemFindMBObjectL1(name);
    if (idx < 0) {
        printf(lbl_0011E5F0, name);
        if (!item->objgrp.node)
            item->objgrp.node = MBNewNode(lbl_00BD492C, unitmat, 1);
        else
            item->objgrp.node->type = 1;
    } else if (!item->objgrp.node) {
        item->objgrp.node = MBNewObject(idx, unitmat, item->objgrp.node, 0);
        MBTreeSetFlags(item->objgrp.node, mbflags, 0);
    } else {
        MBSetObject(item->objgrp.node, idx);
        item->objgrp.node->type = 2;
        MBTreeSetFlags(item->objgrp.node, mbflags, 0);
    }
    item->atree.root = 0;
}

GDL_STATIC void SetSafeRock(struct item *item)
{
    char tname[0x20];
    int health = item->health;
    int max = INFO(item)->health;
    int level;
    int idx;

    if (health == 0)
        level = 0;
    else if (health <= max)
        level = 1;
    else
        level = (health > max * 2) + 2;
    if (level == SAFEROCK_HITS(item))
        return;
    SAFEROCK_HITS(item) = level;
    sprintf(tname, lbl_0011E7E8, INFO(item)->desc, SAFEROCK_HITS(item));
    idx = ItemFindMBObjectL1(tname);
    if (idx < 0) {
        MBTreeSetFlags(item->objgrp.node, 1, 1);
        SAFEROCK_HITS(item) = -1;
    } else {
        MBSetObject(item->objgrp.node, idx);
        if (level == 0) {
            item->active &= ~1;
            item->armor = -1;
        }
    }
    if (level == 0)
        StartFXNoLoop(0x1E, item->objgrp.worldmat[3]);
}

void SafeRockActivate(int idx)
{
    struct item *item = &Items[idx];

    MBTreeClearFlags(item->objgrp.node, 1, 1);
    item->health = INFO(item)->health * 3;
    SAFEROCK_HITS(item) = 0;
    item->armor = INFO(item)->armor;
    SetSafeRock(item);
}

GDL_STATIC int OnWobj(struct worldobj *wobj, int check_enemies)
{
    struct player *pp;
    struct enemy *ep;
    int i;

    for (i = 0, pp = players; i < 4; i++, pp++) {
        if ((pp->state == 1 || pp->state == 8 || PlayerSelecting(i))
            && pp->floor_wobj == wobj)
            return 2;
    }
    if (check_enemies) {
        for (i = 0, ep = enemies; i < NumEnemies; i++, ep++) {
            if (ep->state == 1 && ep->floor_wobj == wobj)
                return 1;
        }
    }
    return 0;
}

#pragma auto_inline(off)
GDL_STATIC int generate_now(struct item *item, float *ipos, int max, int onscreen)
{
    struct gendata *gen = GEN(item);

    if (paused | cam_wait)
        return 0;
    if (gen->counter > 0) {
        gen->counter -= vb_elapsed;
        return 0;
    }
    if (max <= 0)
        return 0;
    if (lbl_00BD48F0 && !onscreen)
        return 0;
    if (game_mode == 0x400C)
        return 0;
    if (DistanceToClosestPlayer(ipos) > 1000.0)
        return 0;
    return 1;
}
#pragma auto_inline(on)

GDL_STATIC void did_generate(struct item *item, int max)
{
    struct gendata *gen = GEN(item);

    gen->counter = (short)((gen->genratio + 1.0f) * (gen->interval * 6.0f));
    gen->genratio += 1.0f / (max * 2.0f);
    if (gen->genratio > 1.0f)
        gen->genratio = 0.0f;
}

GDL_STATIC void generate_single(struct item *item, int algorithm, int must)
{
    struct gendata *gen = GEN(item);
    float rad;
    float ipos[3];
    float idir[3];
    struct enemy *ep;
    int e;

    if (gen->numenemies)
        return;
    rad = INFO(item)->rad;
    ipos[0] = item->objgrp.coll_pos[0];
    ipos[1] = item->objgrp.coll_pos[1];
    ipos[2] = item->objgrp.coll_pos[2];
    idir[0] = item->objgrp.worldmat[2][0];
    idir[1] = item->objgrp.worldmat[2][1];
    idir[2] = item->objgrp.worldmat[2][2];
    e = generate_enemy(ipos, gen->etype, gen->strength, idir, rad, gen->ai, item, must);
    if (e < 0)
        return;
    ep = &enemies[e];
    ep->algorithm = algorithm;
    ep->birth_style = algorithm == 15 ? 2 : 0;
    if (algorithm == 11)
        ep->state = 7;
    ep->ang = ep->genang_offset + gen->ang;
    ep->ang = WRAPANG(ep->ang);
    ep->angbak = ep->ang;
    ep->pyr[1] = ep->ang;
    ep->pyr[0] = 0.0f;
    ep->pyr[2] = 0.0f;
    ep->birth_pos[0] = ep->objgrp.worldmat[3][0];
    ep->birth_pos[1] = ep->objgrp.worldmat[3][1];
    ep->birth_pos[2] = ep->objgrp.worldmat[3][2];
    gen->numenemies++;
}

static void place_logic12(struct gendata *gen, int e)
{
    struct enemy *ep = &enemies[e];
    float svec[3];
    float xform[4][4];
    float p1[3];
    float p2[3];
    float temp[3];

    ep->flag1 = 0;
    switch (gen->num_generated) {
    case 0:
        p1[0] = ep->objgrp.worldmat[3][0];
        p1[1] = ep->objgrp.worldmat[3][1];
        p1[2] = ep->objgrp.worldmat[3][2];
        temp[1] = gen->ang + PI / 2 > PI ? gen->ang + PI / 2 - PI2
                : gen->ang + PI / 2 <= -PI ? gen->ang + (PI / 2 + PI2)
                : gen->ang + PI / 2;
        temp[0] = 0.0f;
        temp[2] = 0.0f;
        CreateYPRMatrix(xform, temp);
        svec[0] = 0.0f;
        svec[1] = 0.0f;
        svec[2] = 3.5f;
        WorldVector(svec, p2, xform);
        ep->dest[0] = p2[0] + p1[0];
        ep->dest[1] = p2[1] + p1[1];
        ep->dest[2] = p2[2] + p1[2];
        if (trans_enemy(e, ep->dest))
            ep->flag1 = 1;
        break;
    case 1:
        p1[0] = ep->objgrp.worldmat[3][0];
        p1[1] = ep->objgrp.worldmat[3][1];
        p1[2] = ep->objgrp.worldmat[3][2];
        temp[1] = WRAPANG(gen->ang - PI / 2);
        temp[0] = 0.0f;
        temp[2] = 0.0f;
        CreateYPRMatrix(xform, temp);
        svec[0] = 0.0f;
        svec[1] = 0.0f;
        svec[2] = 3.5f;
        WorldVector(svec, p2, xform);
        ep->dest[0] = p2[0] + p1[0];
        ep->dest[1] = p2[1] + p1[1];
        ep->dest[2] = p2[2] + p1[2];
        if (trans_enemy(e, ep->dest))
            ep->flag1 = 2;
        break;
    default:
        ep->dest[0] = ep->objgrp.worldmat[3][0];
        ep->dest[1] = ep->objgrp.worldmat[3][1];
        ep->dest[2] = ep->objgrp.worldmat[3][2];
        ep->flag1 = 4;
        break;
    }
    if (ep->flag1) {
        gen->numenemies++;
        gen->num_generated++;
        ep->birth_pos[0] = ep->objgrp.worldmat[3][0];
        ep->birth_pos[1] = ep->objgrp.worldmat[3][1];
        ep->birth_pos[2] = ep->objgrp.worldmat[3][2];
        if (gen->numenemies >= gen->maxenemies) {
            gen->flags = 7;
            gen->num_generated = 3;
        }
    }
}

GDL_STATIC void place_logic13(struct gendata *gen, int e)
{
    struct enemy *ep = &enemies[e];

    if (gen->tail < 0)
        ep->prev_enemy = -1;
    else {
        enemies[gen->tail].next_enemy = e;
        ep->prev_enemy = gen->tail;
    }
    ep->next_enemy = -1;
    gen->tail = e;
    gen->numenemies++;
    gen->num_generated++;
}

GDL_STATIC void place_logic14(struct gendata *gen, int e)
{
    struct enemy *ep = &enemies[e];

    if (gen->num_generated & 1) {
        ep->ang -= PI / 4;
        ep->flag1 = -1;
    } else {
        ep->ang += PI / 4;
        ep->flag1 = 1;
    }
    ep->ang = WRAPANG(ep->ang);
    ep->angbak = ep->ang;
    gen->numenemies++;
    gen->num_generated++;
}

GDL_STATIC float distance_to_closest_player(float *pos)
{
    float dist;
    float min = 100000.0f;
    float dx, dy, dz;
    struct player *pp = players;
    int i;

    for (i = 0; i < 4; i++, pp++) {
        if (pp->state == 1) {
            dx = pos[0] - pp->objgrp.worldmat[3][0];
            dy = pos[1] - pp->objgrp.worldmat[3][1];
            dz = pos[2] - pp->objgrp.worldmat[3][2];
            dist = (float)sqrt(dx * dx + dy * dy + dz * dz);
            if (dist < min)
                min = dist;
        }
    }
    return min;
}

GDL_STATIC void ProcessItemWobjs(void)
{
    int triggerflags;
    float ipos[3];
    int didelevsnd = 0;
    int ptriggerstate;
    float maxdy;
    int triggerstate;
    int hit;
    struct worldobj *wobj;
    struct mbnode *node;
    int i, type, on, alpha, moving;
    float dy;

    for (i = 0; i < lbl_00BD4924; i++) {
        wobj = item_wobjs[i];
        triggerstate = wobj->triggerstate;
        ptriggerstate = wobj->ptriggerstate;
        hit = OnWobj(wobj, 1);
        ipos[0] = wobj->nodeptr->mat[3][0];
        ipos[1] = wobj->nodeptr->mat[3][1];
        ipos[2] = wobj->nodeptr->mat[3][2];
        type = wobj->triggertype & 0xFF;
        triggerflags = (unsigned short)wobj->triggertype >> 8;
        if (item_wobj_snd[i] >= 0.0f && !lbl_00BCDEE4 && !lbl_00BD4CF0) {
            if (type == 0x14 || type == 0x16) {
                if ((ptriggerstate ^ triggerstate) & 0x20) {
                    if (triggerstate & 0x20)
                        AudioBridgeOpen(ipos);
                    else
                        AudioBridgeClose(ipos);
                }
            } else if (item_wobj_snd[i] >= 10.0f) {
                if (item_wobj_snd[i] == 11.0f) {
                    if ((triggerstate & 0x20) && !(ptriggerstate & 0x20)
                        && (wobj->flags & 0xC00000))
                        AudioTrapSwitch(ipos, (int)(item_wobj_snd[i] - 10.0f));
                } else if ((ptriggerstate ^ triggerstate) & 0x10)
                    AudioTrapSwitch(ipos, (int)(item_wobj_snd[i] - 10.0f));
            } else if (triggerstate & 0x10) {
                if (!didelevsnd)
                    didelevsnd = AudioElevator(0, ipos, (int)item_wobj_snd[i]);
            } else if (ptriggerstate & 0x10)
                AudioElevator(2, ipos, (int)item_wobj_snd[i]);
        }
        wobj->ptriggerstate = triggerstate;
        wobj->nocol = 0;
        moving = 0;
        if (wobj->flags & 0x800) {
            if (triggerstate & 0x20)
                WorldPsysActivate(wobj);
            else
                WorldPsysDeActivate(wobj);
        } else if (triggerflags & 0x10) {
            if (triggerflags & 0x20)
                on = (triggerstate & 0x2F) != 0;
            else
                on = (triggerstate & 0xF) == 0;
            wobj->nocol = on ? -1 : 0;
            node = wobj->nodeptr;
            if (node) {
                if (node->flags & 0x200)
                    alpha = 0xFF - node->alpha;
                else
                    alpha = 0;
                if (on) {
                    if (alpha < 0xFF) {
                        if (lbl_00BD4CF0)
                            alpha = 0xFF;
                        else
                            alpha += vb_elapsed * 8;
                        if (alpha >= 0xF8) {
                            MBTreeSetFlags(node, 2, 0);
                            MBTreeSetAlpha(wobj->nodeptr, 0xFF, 1);
                        } else {
                            MBTreeClearFlags(node, 2, 0);
                            MBTreeSetAlpha(wobj->nodeptr, alpha, 1);
                            moving = 1;
                        }
                    }
                } else {
                    MBTreeClearFlags(node, 2, 0);
                    if (alpha) {
                        if (lbl_00BD4CF0)
                            alpha = 0;
                        else
                            alpha -= vb_elapsed * 8;
                        if (alpha < 0)
                            alpha = 0;
                        MBTreeSetAlpha(wobj->nodeptr, alpha, 1);
                        moving = 1;
                    }
                }
            }
        } else if (wobj->flags & 0x2000000) {
            if (!(triggerflags & 8) && hit >= 2) {
                wobj->flags |= 0x300000;
                wobj->triggerstate &= ~0x10;
                continue;
            }
            if (triggerflags & 0x20) {
                if (triggerstate & 0xF) {
                    wobj->flags &= ~0x300000;
                    triggerstate |= 0x30;
                    moving = 1;
                } else if (wobj->flags & 0x800000) {
                    wobj->flags |= 0x300000;
                    triggerstate &= ~0x30;
                } else
                    moving = 1;
            } else {
                if (triggerstate & 0x20)
                    wobj->flags = (wobj->flags & ~0x100000) | 0x200000;
                else
                    wobj->flags = (wobj->flags & ~0x200000) | 0x100000;
                if (((wobj->flags & 0x100000) && (wobj->flags & 0x400000))
                    || ((wobj->flags & 0x200000) && (wobj->flags & 0x800000)))
                    moving = 0;
                else
                    moving = 1;
            }
        } else {
            if (!(triggerflags & 8) && hit >= 2) {
                wobj->nodeptr->mat[3][1] = item_wobj_inity[i] + item_wobj_y[i];
                continue;
            }
            if (triggerstate & 0x20)
                dy = item_wobj_endy[i] - item_wobj_y[i];
            else
                dy = item_wobj_starty[i] - item_wobj_y[i];
            moving = 1;
            maxdy = SPF * 4.0;
            if (dy > 0.001) {
                if (dy > maxdy)
                    dy = maxdy;
            } else if (dy < -0.001) {
                maxdy = -maxdy;
                if (dy < maxdy)
                    dy = maxdy;
            } else if (triggerflags & 0x20)
                triggerstate ^= 0x20;
            else
                moving = 0;
            if (moving) {
                item_wobj_y[i] += dy;
                wobj->flags |= 0x8000000;
            } else
                wobj->flags &= ~0x8000000;
            wobj->nodeptr->mat[3][1] = item_wobj_inity[i] + item_wobj_y[i];
        }
        if (moving) {
            if (!(triggerflags & 8))
                wobj->nocol = 1;
            if (!(triggerstate & 0x10))
                triggerstate |= 0x10;
            wobj->flags |= 0x20000000;
        } else {
            triggerstate &= ~0x10;
            wobj->flags &= ~0x20000000;
        }
        if (!(triggerflags & 0x47) && (!(triggerflags & 0x10) || !hit))
            triggerstate = 0;
        wobj->triggerstate = triggerstate;
    }
    if (!didelevsnd)
        AudioElevator(-1, 0, 0);
}

GDL_STATIC void ProcessEnemyItem(struct item *item, float (*ipos)[4], float (*idir)[4])
{
    float mat1[4][4];
    struct enemydata *ed;
    int etype;
    float dx, dy, dz;
    struct enemy *ep;
    void *crit;
    int e;

    ed = EDATA(item);
    etype = ed->etype;
    if (etype < 0)
        return;
    if ((game_mode & 0x8000) && game_mode != 0x8006 && game_mode != 0x8003)
        return;
    if (!lbl_00BD4BB4 || !lbl_00BD4D28)
        return;
    if (!MBWorldSphereVisible(item->objgrp.worldmat[3], item->visrad * 4.0f))
        return;
    if (ed->etype == 0x1F && NumVirtualPlayers <= 1)
        return;
    dx = lbl_00BEB70C[0] - item->objgrp.worldmat[3][0];
    dy = lbl_00BEB710 - item->objgrp.worldmat[3][1];
    dz = lbl_00BEB714 - item->objgrp.worldmat[3][2];
    dx = (float)sqrt(dx * dx + dy * dy + dz * dz);
    if (dx > 50.0)
        return;
    if (etype == 0x1D || etype == 0x1E || etype == 0x20) {
        if (EnemyShrink != 1.0 && item->objgrp.node)
            MBTreeSetScale(item->objgrp.node, EnemyShrink, EnemyShrink, EnemyShrink);
        if (!(ed->flags & 1))
            return;
        if (!(item->active & 1)) {
            item->active |= 1;
            item->daction = 1;
            return;
        }
        if (item->activetime > 0)
            return;
    }
    (*ipos)[0] = item->objgrp.coll_pos[0];
    (*ipos)[1] = item->objgrp.coll_pos[1];
    (*ipos)[2] = item->objgrp.coll_pos[2];
    (*idir)[0] = item->objgrp.worldmat[2][0];
    (*idir)[1] = item->objgrp.worldmat[2][1];
    (*idir)[2] = item->objgrp.worldmat[2][2];
    switch (etype) {
    case 0x1D:
        crit = CritterNewInst(3, 0, item->objgrp.worldmat);
        break;
    case 0x20:
        crit = CritterNewInst(7, 0, item->objgrp.worldmat);
        break;
    case 0x21:
        crit = CritterNewInst(8, 0, item->objgrp.worldmat);
        break;
    default:
        crit = 0;
        break;
    }
    if (crit) {
        DeleteItem(item, 0);
        if (ed->rad > 0.0)
            CRITTER_SIGHT(crit) = level_data->ene_visrad * ed->rad;
        if (ed->pickup >= 0)
            CRITTER_ITEM(crit) = &Items[ed->pickup];
        return;
    }
    e = generate_enemy(*ipos, etype, ed->strength, *idir, 1.0f, ed->ai, 0, 1);
    if (e >= 0) {
        ep = &enemies[e];
        ep->birth_style = 1;
        ep->endurance = 1;
#if defined(_M_IX86)
        ep->ang = (float)atan2(idir[0][0], idir[2][0]);
#else
        /* idir[2][0] is 32 bytes past ProcessItems' 16-byte idir. On the
         * Xbox that is 16 bytes above ProcessItems' return address: the
         * ebp that game_main (or init_next_level) saved, which nothing
         * between XapiThreadStartup's SEH frame and here changes, so it
         * is a main-thread stack address (0xD00xxxxx) read as a float,
         * about -8.6e9. The angle comes out as pi or -pi by the sign of
         * the direction's x. 64-bit builds have something else there.
         * Read what the Xbox reads. */
        {
            static const union { unsigned int u; float f; } xbox_ebp = { 0xD0000000u };
            ep->ang = (float)atan2((*idir)[0], xbox_ebp.f);
        }
#endif
        ep->ang = WRAPANG(ep->ang);
        ep->pyr[1] = ep->angbak = ep->ang;
        CreateYPRMatrix(mat1, ep->pyr);
        CopyMat3(mat1, ep->objgrp.worldmat);
        UpdateObjWorldMat(&ep->objgrp);
        ep->birth_pos[0] = ep->objgrp.worldmat[3][0];
        ep->birth_pos[1] = ep->objgrp.worldmat[3][1];
        ep->birth_pos[2] = ep->objgrp.worldmat[3][2];
        if (ep->type != 0x1F && ep->type != 0x1E && !ed->strength)
            ep->state = 6;
        else if (ed->strength < 4)
            ep->stun_timer = 0x1E;
        if (ep->type == 0x1E)
            ep->sight = 1000.0f;
        else if (ed->rad > 0.0)
            ep->sight = level_data->ene_visrad * ed->rad;
        if (ed->interval > 0) {
            if (ed->interval == 1)
                ep->idle_time = 0.0f;
            else
                ep->idle_time = ed->interval * 0.1;
        }
        if (ed->pickup >= 0)
            ep->gotitem = &Items[ed->pickup];
        DeleteItem(item, 0);
        return;
    }
    if (e > -99 && (ed->strength >= 4 || lbl_00BD4D28 > 1)) {
        if (e == -5)
            printf(lbl_0011E8A4, enemy_names[etype], ed->strength);
        else
            printf(lbl_0011E8D4, enemy_names[etype], ed->ai, reason_tab[-e - 1]);
    }
    DeleteItem(item, 0);
}

GDL_STATIC int SkipItem(struct item *item)
{
    int skip = 0;

    switch (item->info->type) {
    case 1:
        if (ITEM_DATA_LINK(item))
            skip = 1;
        break;
    case 8:
        if ((item->action != 2 && item->action != 4) || !(item->active & 1))
            skip = 1;
        break;
    case 13:
        skip = 1;
        break;
    }
    return skip;
}

#pragma auto_inline(off)
GDL_STATIC void ReplaceItemAtreeHeader(struct item *item, struct atreeheader *header)
{
    if (item->atree.root)
        AtreeDelete(&item->atree);
    item->atree.root = AtreeInit(header, &item->atree, 0, 0x800);
    MBNodeSetParent(item->atree.root->node, item->objgrp.node);
}

GDL_STATIC void ReplaceItemAtree(struct item *item, struct atreelist *list, char *desc)
{
    struct atreeheader *header = AtreeMatch(list, desc, 1);

    if (item->atree.root)
        AtreeDelete(&item->atree);
    item->atree.root = AtreeInit(header, &item->atree, 0, 0x800);
    MBNodeSetParent(item->atree.root->node, item->objgrp.node);
}

#pragma auto_inline()

void AddItemInstList(void)
{
    struct item *ip;
    struct iteminst *inst;
    int count;
    int n;
    int i;

    n = WorldInfo.niteminsts;
    inst = WorldInfo.iteminst;
    count = 0;
    lbl_00BD4928 = vb_counter;
    SetPlayerVars();
    lbl_00BD12B8 = n + 500;
    Items = AllocMem(lbl_00BD12B8 * sizeof(struct item));
    for (i = 0; i < n; i++) {
        ip = NewItem(&inst[i], inst[i].pos, inst[i].pyr);
        if (ip && ip->info && ip->info->type == 1 && INFO(ip)->subtype == 1 && show_item(ip))
            count++;
    }
    lbl_00BD4AD8 = count;
    ProcessItemWobjs();
    for (i = 0; i < NumItems; i++)
        PlaceItem(&Items[i]);
    MatchTransporters();
    LinkTriggers();
}

GDL_STATIC struct item *find_closest_item(float *pos, float rad, int type, float *mindist, float *mindist2)
{
    struct item *best = 0;
    float tpos[3];
    float mind = 100000.0f;
    float mind2 = 100000.0f;
    struct item *ip;
    float d;
    int idx;

    StartItemGrid(pos, rad);
    for (idx = NextGridItem(); idx >= 0; idx = NextGridItem()) {
        ip = &Items[idx];
        if (ip->active == -1 || (ip->active & 0x8100) || !INFO(ip)->visible)
            continue;
        if (type) {
            if (ip->info->type != type)
                continue;
            if (type == 4 && (ENEMY_ITEM_FLAGS(ip) & 1))
                continue;
        }
        if (ip->info->type == -1 || ip->minoff || SkipItem(ip))
            continue;
        tpos[2] = ip->objgrp.coll_pos[2];
        tpos[0] = ip->objgrp.coll_pos[0] - pos[0];
        tpos[2] -= pos[2];
        d = fqdist(tpos[0], tpos[2]) - INFO(ip)->rad;
        if (d < mind2)
            mind2 = d;
        if ((ip->active & 0x40) || (ip->active & 0x4000)) {
            if (d < mind) {
                mind = d;
                best = ip;
            }
        }
    }
    if (mindist)
        *mindist = mind;
    if (mindist2)
        *mindist2 = mind2;
    return best;
}

#pragma auto_inline(off)
GDL_STATIC void ActivateNearestEnemy(float *pos)
{
    float mindist;
    struct item *ip = find_closest_item(pos, 10.0f, 4, &mindist, 0);

    if (ip && mindist < 10.0)
        ENEMY_ITEM_FLAGS(ip) |= 1;
}

#pragma auto_inline()

int DoEnemyItemCollide(int num, float *startp, float *endp, int didmove)
{
    struct enemy *ep = &enemies[num];
    float rad = ep->rad * 0.5;
    struct item *ip;
    float mindist;
    float d;
    int t;
    int res = 0;

    if (!didmove) {
        if (ep->coll_ip) {
            if (ItemCollSub(ep->coll_ip, startp, endp, 0, rad, rad * 1.5) >= 0.0) {
                ip = ep->coll_ip;
                goto hit;
            }
            goto done;
        }
    } else {
        ep->skip_itemcol -= vb_elapsed;
    }
    if (ep->skip_itemcol > 0)
        goto done;
    ip = find_closest_item(endp, rad, 0, 0, &mindist);
    d = mindist - rad;
    if (d > 0.0f) {
        t = d * (ep->atts.invspeed * 0.5);
        ep->skip_itemcol = t < 30 ? t : 30;
    }
    if (ip && ItemCollSub(ip, startp, endp, 0, rad, rad * 1.5) >= 0.0) {
hit:
        if (ip && (res = EnemyItemCollision(num, ip))) {
            ep->coll_ip = ip;
            return res;
        }
    }
done:
    ep->coll_ip = 0;
    return res;
}

/* SetItem's scalar data fields, by their Xbox item offset (0xDC on), taken
 * from &data so they hold on 64-bit builds too. Pointer fields use the
 * union's named members (shared/item.h). */
#define D_AT(ip, o) ((char *)&(ip)->data + ((o) - 0xDC))
#define D_S(ip, o) (*(short *)D_AT(ip, o))
#define D_US(ip, o) (*(unsigned short *)D_AT(ip, o))
#define D_C(ip, o) (*(char *)D_AT(ip, o))
#define D_UC(ip, o) (*(unsigned char *)D_AT(ip, o))
#define D_I(ip, o) (*(int *)D_AT(ip, o))
#define D_F(ip, o) (*(float *)D_AT(ip, o))
/* iteminst params, by offset into the union. */
#define P_S(in, o) (*(short *)((char *)(in)->params + (o)))
#define P_US(in, o) (*(unsigned short *)((char *)(in)->params + (o)))
#define P_C(in, o) (*(char *)((char *)(in)->params + (o)))
#define P_UC(in, o) (*(unsigned char *)((char *)(in)->params + (o)))
#define P_I(in, o) (*(int *)((char *)(in)->params + (o)))
#define P_F(in, o) (*(float *)((char *)(in)->params + (o)))
/* A random info row: the count and the info indices to pick from. */
#define RAND_COUNT(ip) ((ip)->info.raw[0])
#define RAND_IDX(ip) ((short *)((char *)(ip) + 8))
#define ROW(ip) ((struct iteminfo_row *)(ip))
#define INFO_AT(i) ((struct iteminfo *)&((struct iteminfo_row *)WorldInfo.iteminfo)[i])
#define CRITTER_ATREES(c) (*(struct atreelist **)(*(char **)((char *)(c) + 0x120) + 0x28))

void SetItem(struct item *item, struct iteminst *inst, struct iteminfo *info, float (*mat)[4])
{
    int subtype;
    struct atreeheader *header;
    char tname[0x20];
    int hasgeo = 1;
    char tbuf[0x20];
    int type;
    int tflags;
    int waves;
    struct worldobj *wobj;
    struct worldanim *wa;
    short etype;
    struct anode *an;
    unsigned int max;
    int r;
    int lvl;
    int idx;
    int i;

    while (info->type == -1) {
        max = RAND_COUNT(info);
        if (max)
            r = ((lbl_00BD4928 >> 5) + (item - Items)) % max;
        else
            r = 0;
        lbl_00BD4928 += 439;
        info = INFO_AT(RAND_IDX(info)[r]);
    }
    type = info->type;
    subtype = ROW(info)->subtype;
    if (type == 1) {
        switch (subtype) {
        case 2:
            if (inst && P_S(inst, 0) > 1) {
                info = INFO_AT(FindInfoIndex(1, 2, lbl_0011E604));
                type = info->type;
                subtype = ROW(info)->subtype;
            }
            break;
        case 12:
            printf(lbl_0011E60C, mat[3][0], mat[3][1], mat[3][2]);
            item->active = -1;
            return;
        case 15:
            if (CurWorld == 13 && (lbl_00136240 || AnyPlayerHasAllCrystals(1))) {
                item->active = -1;
                return;
            }
            break;
        }
    }
    item->info = info;
    item->coll_offset[0] = ROW(info)->coloffset[0];
    item->coll_offset[1] = ROW(info)->coloffset[1];
    item->coll_offset[2] = ROW(info)->coloffset[2];
    item->coll_offset[1] += 1.0;
    item->visrad = (ROW(info)->rad > ROW(info)->height ? ROW(info)->rad : ROW(info)->height) * 2;
    item->objgrp.flags = 0;
    if (fabs(item->coll_offset[2]) + fabs(item->coll_offset[0]) < 0.01)
        item->objgrp.flags = 2;
    item->ctriidx = inst ? inst->ctriidx : -1;
    item->nctris = inst ? inst->nctris : 0;
    item->active = ROW(info)->activetype;
    item->activetime = 0;
    item->action = 0;
    item->paction = 0;
    item->daction = 0;
    item->minplayers = inst ? inst->minplayers : 0;
    if (inst && (inst->flags & 1))
        item->active |= 0x40;
    item->playermask = 0;
    item->opener = -1;
    item->minoff = !show_item(item);
    header = ROW(info)->header;
    if (inst && inst->desc[0])
        strncpy(tname, inst->desc, 0x10);
    else
        strcpy(tname, ROW(info)->desc);
    item->armor = ROW(info)->armor;
    item->health = ROW(info)->health;
    switch (type) {
    case 4:
        D_C(item, 0xDE) = inst ? P_S(inst, 0) : 1;
        D_C(item, 0xDF) = inst ? P_S(inst, 2) : -1;
        D_S(item, 0xDC) = EnemyDescType(ROW(info)->desc);
        D_F(item, 0xE0) = atan2(mat[2][0], mat[2][2]);
        D_I(item, 0xE4) = 0;
        D_F(item, 0xE8) = inst ? P_F(inst, 4) : 0.0;
        D_S(item, 0xEC) = inst ? P_S(inst, 8) : 0;
        if (lbl_00BD4D48 || D_C(item, 0xDF) < 0)
            D_C(item, 0xDF) = lbl_0011D308[D_S(item, 0xDC)];
        hasgeo = 0;
        D_S(item, 0xDC) = GetEnemyType(D_S(item, 0xDC), D_C(item, 0xDE));
        if (D_S(item, 0xDC) == 0x20) {
            if (CritterTypeLoaded(7, 0)) {
                item->active &= ~1;
                hasgeo = 1;
                header = AtreeMatch(CRITTER_ATREES(CritterTypeLoaded(7, 0)), lbl_0011E628, 1);
            }
            D_C(item, 0xDE) = 1;
        } else if (D_S(item, 0xDC) == 0x1D) {
            if (lbl_00BDAF80[0x1D]) {
                item->active &= ~1;
                hasgeo = 1;
                header = AtreeMatch(lbl_00BDAF80[0x1D], lbl_0011E634, 1);
            } else if (CritterTypeLoaded(3, 0)) {
                item->active &= ~1;
                hasgeo = 1;
                header = AtreeMatch(CRITTER_ATREES(CritterTypeLoaded(3, 0)), lbl_0011E640, 1);
            }
            D_C(item, 0xDE) = 1;
        } else if (D_S(item, 0xDC) == 0x1E && lbl_00BDAF80[0x1E]) {
            item->active &= ~1;
            hasgeo = 1;
            switch (D_C(item, 0xDE)) {
            case 1:
                D_I(item, 0xE4) |= 1;
            case 0:
                header = AtreeMatch(lbl_00BDAF80[0x1E], lbl_0011E64C, 1);
                D_C(item, 0xDE) = 1;
                break;
            case 3:
                D_I(item, 0xE4) |= 1;
            case 2:
                header = AtreeMatch(lbl_00BDAF80[0x1E], lbl_0011E65C, 1);
                D_C(item, 0xDE) = 2;
                break;
            }
        }
        break;
    case 2:
        D_S(item, 0xDC) = inst ? P_I(inst, 0) : -1;
        D_S(item, 0xDE) = 0;
        item->data.container.attatch = 0;
        item->data.container.contents = 0;
        D_F(item, 0xE0) = atan2(mat[2][0], mat[2][2]);
        D_S(item, 0xEC) = inst ? P_S(inst, 4) : 0;
        break;
    case 5:
        wobj = 0;
        if (inst) {
            switch (subtype) {
            case 0x16: tflags = 0x12; break;
            case 0x14: tflags = 0x10; break;
            case 0x15: tflags = 8; break;
            case 0x19: tflags = 0x804; break;
            case 0x1A: tflags = 2; break;
            case 0x1B: tflags = 0x80C; break;
            case 0x1C: tflags = 9; break;
            case 0x17:
            case 0x1D: tflags = 0xA; break;
            default: tflags = P_S(inst, 2) | 8; break;
            }
            subtype |= (unsigned char)tflags << 8;
            if (P_S(inst, 0) >= 0) {
                if (P_S(inst, 0) >= WorldInfo.nwobjs)
                    printf(lbl_0011E66C, WorldInfo.nwobjs);
                else {
                    wobj = &WorldInfo.wobjs[P_S(inst, 0)];
                    if (!wobj->nodeptr) {
                        printf(lbl_0011E688, wobj);
                        wobj = 0;
                    }
                }
            }
            item->data.trigger.target = wobj;
            if (wobj) {
                if (wobj->flags & 0x800)
                    wobj->flags |= 0x10000000;
                AddItemWobj(wobj, subtype, P_S(inst, 8), P_S(inst, 0xA), P_C(inst, 5));
                wobj->triggerstate = wobj->ptriggerstate = 0;
                wobj->flags |= 0x100000;
            }
            D_S(item, 0xE0) = (P_US(inst, 2) & ~0xFF) | tflags;
            if (P_UC(inst, 4) == 0xFF)
                D_F(item, 0xE8) = 0.01f;
            else
                D_F(item, 0xE8) = P_UC(inst, 4) * 0.5;
            D_C(item, 0xE2) = P_C(inst, 6);
            D_C(item, 0xE3) = P_C(inst, 7);
        } else {
            item->data.trigger.target = 0;
            D_S(item, 0xE0) = 0;
            D_I(item, 0xE8) = 0;
            D_C(item, 0xE2) = 0;
            D_C(item, 0xE3) = 0;
        }
        item->data.trigger.next = 0;
        D_S(item, 0xEC) = 0;
        D_S(item, 0xEE) = -1;
        if (wobj && CurWorld == 13) {
            waves = 0;
            switch (D_UC(item, 0xE2)) {
            case 0x68:
            case 0xC7:
                for (i = 0; i < 4; i++)
                    if (players[i].state)
                        waves |= PlayerWaves(&players[i], 8);
                if (waves & 1) {
                    wa = FindWobjWanim(wobj);
                    wobj->triggerstate = wobj->ptriggerstate = 0x2F;
                    wobj->flags |= 0xA00000;
                    if (wa)
                        wa->frame = wa->nframes - 1;
                }
                break;
            }
        }
        break;
    case 12:
        if (inst && P_I(inst, 0) >= 0) {
            item->data.rot.target = &WorldInfo.wobjs[P_I(inst, 0)];
            D_I(item, 0xE0) = P_I(inst, 4);
        } else {
            item->data.rot.target = 0;
            D_I(item, 0xE0) = 0;
        }
        D_F(item, 0xE4) = inst ? P_F(inst, 8) : 0.0;
        D_I(item, 0xE8) = 0;
        if (INFO(item)->subtype != 2)
            hasgeo = 0;
        break;
    case 3:
        item->visrad *= 4.0;
        D_C(item, 0xDE) = 0;
        D_C(item, 0xDF) = inst ? P_S(inst, 4) : 0;
        D_C(item, 0xE7) = inst ? P_S(inst, 6) : 0;
        D_C(item, 0xE0) = 0;
        D_C(item, 0xE3) = inst ? P_S(inst, 2) : 0;
        D_S(item, 0xDC) = etype = EnemyDescType(ROW(info)->desc);
        if (etype == 3) {
            idx = FindInfoIndex(type, subtype, lbl_0011E6B0);
            if (idx >= 0)
                item->info = INFO_AT(idx);
        }
        if (lbl_00BD4D48 || D_C(item, 0xE3) < 0)
            D_C(item, 0xE3) = lbl_0011D308[etype];
        GEN_LEVEL(item) = inst ? P_S(inst, 0) : 1;
        if (GEN_LEVEL(item) < 1) {
            printf(lbl_0011E6B4, mat[3][0], mat[3][1], mat[3][2], GEN_LEVEL(item));
            GEN_LEVEL(item) = 1;
        }
        D_C(item, 0xE1) = -1;
        D_I(item, 0xE8) = 0;
        D_S(item, 0xE4) = 0;
        D_C(item, 0xE6) = 0;
        D_F(item, 0xEC) = atan2(mat[2][0], mat[2][2]);
        item->activetime = 0x28;
        item->health *= GEN_LEVEL(item);
        lvl = GEN_LEVEL(item) - 1;
        if (lvl < 0)
            lvl = 0;
        else if (lvl > 2)
            lvl = 2;
        if (!D_C(item, 0xDF))
            D_C(item, 0xDF) = gen_maxenemies[lvl];
        if (!D_C(item, 0xE7))
            D_C(item, 0xE7) = gen_mininterval[lvl];
        D_C(item, 0xDF) = D_C(item, 0xDF) * level_data->gen_max;
        D_UC(item, 0xE7) = D_UC(item, 0xE7) * level_data->gen_rate;
        item->health = item->health * level_data->gen_health;
        if (CurWorld == 5) {
            *(int *)INFO(item)->desc = *(int *)lbl_0011E6E0;
            D_S(item, 0xDC) = -2;
            GEN_LEVEL(item) = 2;
        } else if (CurWorld == 6) {
            *(int *)INFO(item)->desc = *(int *)lbl_0011E6E4;
            D_S(item, 0xDC) = -3;
            GEN_LEVEL(item) = 3;
        }
        D_S(item, 0xDC) = GetEnemyType(D_S(item, 0xDC), D_C(item, 0xDE));
        ItemGenDesc(tname, item);
        header = AtreeMatchAnyHeader(tname, 1);
        break;
    case 8:
        D_F(item, 0xDC) = inst ? P_S(inst, 0) : 0.0f;
        if (D_F(item, 0xDC) == 0.0f)
            D_F(item, 0xDC) = INFO(item)->value;
        D_S(item, 0xE0) = inst ? P_S(inst, 2) : 0;
        if (D_S(item, 0xE0))
            INFO(item)->activeoff = D_S(item, 0xE0) * -3;
        D_F(item, 0xDC) = level_data->trap_damage * D_F(item, 0xDC);
        item->health = item->health * level_data->gen_health;
        item->activetime = GetActiveTime(ROW(info)->activeoff * 2, 0) * level_data->trap_rate;
        break;
    case 9:
        if (P_I(inst, 0))
            D_S(item, 0xDC) = -1;
        else
            D_S(item, 0xDC) = FindWave(&P_C(inst, 4));
        D_I(item, 0xE0) = 0;
        item->active = (item->active & ~1) | 0x40;
        break;
    case 11:
        D_I(item, 0xDC) = inst ? P_I(inst, 0) : 0;
        D_I(item, 0xE0) = inst ? P_I(inst, 4) : 0;
        item->data.trans.dest = 0;
        break;
    case 13:
        D_F(item, 0xDC) = inst ? P_F(inst, 0) : 0.0f;
        D_S(item, 0xE8) = inst ? P_I(inst, 4) : 0;
        if (inst && !D_S(item, 0xE8)) {
            for (i = 0; i < strlen(inst->desc); i++)
                inst->desc[i] = toupper(inst->desc[i]);
            D_I(item, 0xE0) = AudioFindSound(inst->desc, 0x10, 1);
        } else
            D_I(item, 0xE0) = -1;
        D_S(item, 0xEA) = 0;
        D_S(item, 0xEC) = inst ? P_S(inst, 8) : 0;
        D_S(item, 0xEE) = inst ? P_S(inst, 0xA) : 0;
        strncpy(INFO(item)->desc, inst->desc, 0x10);
        item->data.sound.parent = FindWorldAnimNode(mat[3], 10.0f);
        item->active |= 0x40;
        hasgeo = 0;
        break;
    case 10:
        D_S(item, 0xDC) = inst ? P_S(inst, 0) : 0;
        D_S(item, 0xDE) = inst ? P_S(inst, 2) : 1;
        if (D_S(item, 0xDC) <= 0)
            D_S(item, 0xDC) = INFO(item)->subtype;
        switch (D_S(item, 0xDC)) {
        case 0x28:
        case 0x31:
        case 0x33:
        case 0x34:
        case 0x35:
            item->active |= 0x40;
        }
        if (D_S(item, 0xDC) == 0x29) {
            item->health *= D_S(item, 0xDE);
            sprintf(tname, lbl_0011E6E8, INFO(item)->desc, D_S(item, 0xDE));
        }
        D_S(item, 0xE0) = 0;
        D_S(item, 0xE2) = 0;
        D_I(item, 0xE4) = 0;
        D_I(item, 0xE8) = 0;
        D_I(item, 0xEC) = 0;
        break;
    case 1:
        D_I(item, 0xDC) = INFO(item)->magic;
        D_I(item, 0xE0) = INFO(item)->value;
        D_F(item, 0xE4) = INFO(item)->activeon;
        item->data.powerup.container = 0;
        D_S(item, 0xEC) = 0;
        subtype = INFO(item)->subtype;
        switch (subtype) {
        case 10:
            lbl_00BD4870[0] = mat[3][0];
            lbl_00BD4870[1] = mat[3][1];
            lbl_00BD4870[2] = mat[3][2];
            lbl_00BD48DC = item;
            break;
        case 14:
            if (inst)
                D_I(item, 0xE0) = P_S(inst, 0);
            break;
        case 2:
            if (inst)
                D_I(item, 0xE0) = P_S(inst, 0);
            if (D_I(item, 0xE0) < 1)
                D_I(item, 0xE0) = 1;
            break;
        case 15:
            D_I(item, 0xE0) = crystal_order[D_I(item, 0xE0)];
            break;
        case 13:
            lbl_00BD4AE8 = item;
            break;
        }
        break;
    case 7:
        WorldHasGates++;
        break;
    }
    if (item->atree.root) {
        AtreeDelete(&item->atree);
        item->atree.root = 0;
    }
    if (hasgeo && (!inst || !(inst->flags & 2))) {
        tflags = 0;
        if (inst && (inst->flags & 4))
            tflags = 0x80000;
        SetItemGeo(item, header, tname, tflags);
    }
    else if (!item->objgrp.node)
        item->objgrp.node = MBNewNode(lbl_00BD492C, unitmat, 1);
    else
        item->objgrp.node->type = 1;
    CopyMat4(mat, item->objgrp.node->mat);
    CopyMat4(mat, item->objgrp.worldmat);
    if (item->minoff)
        MBTreeSetFlags(item->objgrp.node, 2, 0);
    UpdateObjWorldMat(&item->objgrp);
    UpdateObjOffsets(&item->objgrp, item->coll_offset, item->coll_offset);
    MBTreeSetZsortAdd(item->objgrp.node, 20.0f, 1);
    switch (type) {
    case 1:
        if (subtype == 15 && CurWorld == 13 && TowerNewPlayer) {
            item->active |= 0x800;
            MBTreeSetAlpha(item->objgrp.node, 0xFF, 1);
        }
        break;
    case 2:
        if (item->atree.root) {
            sprintf(tbuf, lbl_0011E6F0, tname);
            idx = MBOX_FindObject_Sub(tbuf, lbl_00BD4AEC, lbl_00BD4AEC, -1);
            if (idx >= 0 && (an = AtreeFindMbidxNode(item->atree.root, idx))) {
                item->data.container.attatch = an->node;
                MBTreeSetFlags(an->node, 1, 0);
            }
        }
        break;
    case 8:
        item->atree.animinfo.flags |= 4;
        break;
    }
}

/* DamageItem is in full (.46.c, listed in nonmatching.txt): the original's
 * shape and frame but not its registers. Cases 3, 5 and 10 and the magic read
 * go through item->info, which keeps data in its own frame slot as in the
 * original. The original still keeps level_data in edi and nodmg in ebx with
 * kill in memory (ours enregisters kill and nodmg instead), pairs dlvl with
 * strength and plvl with res in its slots, and converts the barrels' -2 with
 * fild where cl folds it to a constant. */
float DamageItem(struct item *item, float damage, int dmgtype, int player)
{
    char tname[0x20];
    struct iteminfodata *data = ITEMDATA(item);
    int kill = 0;
    float ipos[3];
    int hit;
    int strength;
    int res;
    struct iteminfo_row *cinfo;
    struct atreeheader *header;
    struct item *ip;
    int maxhp;
    int idx;
    int i;
    int nodmg;

    if (item->info->type == 3 && player >= 0 && level_data->plevel > 0.0f) {
        float plvl;
        float dlvl;
        float scale = 1.0f;

        dlvl = level_data->plevel;
        plvl = players[player].lv;
        if (plvl < dlvl)
            scale = 1.0 - (dlvl - plvl) * 0.01;
        else if (plvl > dlvl)
            scale = 1.0 + (plvl - dlvl) * 0.1;
        damage *= scale;
        if (damage < 1.0)
            damage = 1.0f;
    }
    nodmg = dmgtype & 0x800;
    if (nodmg) {
        if (damage <= 2.0f)
            res = -1;
        else
            res = -2;
        damage = 0.0f;
        hit = 0;
    } else {
        if (item->armor >= 0) {
            damage -= item->armor;
            if (damage <= 0.0f)
                damage = 1.0f;
            item->health -= Round(damage);
            if (item->health < 0)
                item->health = 0;
            kill = item->health == 0;
        }
        if (item->armor == -1) {
            res = -1;
            hit = 0;
        } else {
            res = item->health;
            hit = 1;
        }
    }
    ipos[0] = item->objgrp.coll_pos[0];
    ipos[1] = item->objgrp.coll_pos[1] + 2.0;
    ipos[2] = item->objgrp.coll_pos[2];
    switch (item->info->type) {
    case 1:
        switch (data->subtype) {
        case 2:
        case 10:
        case 11:
        case 12:
        case 13:
        case 14:
        case 15:
        case 16:
            break;
        case 4:
            if (res == 0) {
                start_magic(-1, item->objgrp.attn_pos, 0.8f, ITEMDATA(item)->magic, res);
                DeleteItem(item, 1);
            }
            break;
        case 3:
            if (res == -2) {
                if (item->health == 2) {
                    ReplaceItemAtree(item, lbl_00BD12C4, lbl_0011E9D0);
                    ITEM_DATA_AMT(item) = -100;
                } else {
                    ReplaceItemAtree(item, lbl_00BD12C4, lbl_0011E9D8);
                    ITEM_DATA_AMT(item) = -50;
                }
                kill = 1;
                NewHelp(0x88, -1, 0);
            }
        default:
            if ((dmgtype & 0x400) && damage >= 5.0f) {
                StartFXMat(0x20, item->objgrp.worldmat);
                StartFXMat(0x21, item->objgrp.worldmat);
                MBOX_NewObject(lbl_0011E9E0, item->objgrp.node->mat, item->objgrp.node->parent, 0x80800);
                DeleteItem(item, 1);
                NewHelp(0x87, -1, 0);
            }
            break;
        case 1:
            if ((dmgtype & 0x400) && damage >= 5.0f) {
                StartFXMat(0x20, item->objgrp.worldmat);
                StartFXMat(0x21, item->objgrp.worldmat);
                ReplaceItemAtree(item, lbl_00BD12C4, lbl_0011E9EC);
                ITEM_DATA_AMT(item) = 10;
            }
            break;
        }
        break;
    case 2:
        cinfo = 0;
        if (ITEM_DATA_KIND(item) >= 0)
            cinfo = &((struct iteminfo_row *)WorldInfo.iteminfo)[ITEM_DATA_KIND(item)];
        if (cinfo && (dmgtype & 0x200) && EnemyDescType(cinfo->desc) == 0x1E && data->subtype != 0x2B) {
            data->subtype = 1;
            ITEM_DATA_KIND(item) = FindInfoIndex(1, 3, lbl_0011E9F8);
            AudioDeathDies(ipos);
            SAFEROCK_HITS(item) = damage * 3.0f;
            hit = 1;
            break;
        }
        if (kill && (item->active & 0x200)) {
            if (item->active & 1)
                break;
            item->active |= 1;
            OpenChest(item, 0);
            if (data->subtype == 0x2B) {
                AudioWoodBarrel(ipos);
                NewHelp(0x1B, -1, ipos);
            }
            break;
        }
        if ((dmgtype & 0x400) && damage >= 5.0f) {
            if (data->subtype == 0x2C) {
                item->active |= 1;
                item->action = item->daction = 2;
                OpenChest(item, 0);
                break;
            }
            if (cinfo && EnemyDescType(cinfo->desc) == 0x1E)
                OpenChest(item, 0);
            StartFXMat(0x1F, item->objgrp.worldmat);
            StartFXMat(0x21, item->objgrp.worldmat);
            if (data->subtype == 0x30)
                MBOX_NewObject(lbl_0011EA00, item->objgrp.node->mat, item->objgrp.node->parent, 0x80800);
            else
                MBOX_NewObject(lbl_0011EA0C, item->objgrp.node->mat, item->objgrp.node->parent, 0x80800);
            DeleteItem(item, 1);
        }
        break;
    case 3:
        maxhp = ITEMDATA(item)->health * level_data->gen_health;
        if (res < 0)
            break;
        if (kill)
            strength = 0;
        else if (item->health <= maxhp)
            strength = 1;
        else
            strength = (item->health > maxhp * 2) + 2;
        if (strength != GEN_LEVEL(item)) {
            GEN_LEVEL(item) = strength;
            if (strength == 0)
                item->armor = -1;
            else
                ITEM_DATA_BYTE3(item) *= 2;
            if (ITEM_DATA_BYTE7(item) == 0x1C || ITEM_DATA_BYTE7(item) == 0x1D)
                ITEM_DATA_BYTE7(item) = 0;
            if (ITEM_DATA_BYTE7(item) == 0x1E)
                ITEM_DATA_BYTE7(item) = 0;
            ItemGenDesc(tname, item);
            header = AtreeMatchAnyHeader(tname, 1);
            if (header)
                ReplaceItemAtreeHeader(item, header);
            else if ((idx = ItemFindMBObjectL1(tname)) < 0)
                DeleteItem(item, 0);
            else
                MBSetObject(item->objgrp.node, idx);
            if (strength == 0) {
                item->active &= ~1;
                item->armor = -1;
                StartGenHitFx(item->objgrp.worldmat, ITEM_DATA_KIND(item), 1);
            } else
                StartGenHitFx(item->objgrp.worldmat, ITEM_DATA_KIND(item), 0);
        }
        if (strength == 0) {
            AudioGeneratorDies(ipos, ITEM_DATA_KIND(item));
            for (i = 0; i < NumEnemies; i++)
                if (item == enemies[i].generator)
                    enemies[i].generator = 0;
        } else
            AudioGeneratorDamaged(ipos, ITEM_DATA_KIND(item));
        break;
    case 10:
        if (res < 0)
            break;
        if (hit && !kill && ITEMDATA(item)->subtype != 0x29)
            ITEM_DATA_SHORT2(item) = 1;
        switch (data->subtype) {
        case 0x2C:
            if (kill) {
                float amt = level_data->trap_damage * 30.0;

                item->active |= 1;
                StartExplosion(item->objgrp.worldmat, amt, 0x18);
                AudioBarrelExplode(ipos);
                MBOX_NewObject(lbl_0011EA18, item->objgrp.node->mat, item->objgrp.node->parent, 0x80800);
                res = -2;
                return res;
            }
            AudioWeaponHitBarrel(ipos);
            break;
        case 0x2D:
            if (kill) {
                float amt = level_data->trap_damage * 10.0;

                item->active |= 1;
                StartExplosion(item->objgrp.worldmat, amt, 0x19);
                AudioPoisonBarrel(ipos);
                MBOX_NewObject(lbl_0011EA20, item->objgrp.node->mat, item->objgrp.node->parent, 0x80800);
                res = -2;
                return res;
            }
            AudioWeaponHitBarrel(ipos);
            break;
        case 0x2A:
            AudioExplodeWall(ipos, item->health);
            if (kill)
                DeleteItem(item, 0);
            break;
        case 0x29:
            if (SAFEROCK_HITS(item) >= 0) {
                SetSafeRock(item);
                kill = 0;
            } else if (kill)
                DeleteItem(item, 0);
            break;
        default:
            if (kill) {
                item->active |= 1;
                AudioWoodBarrel(ipos);
                kill = 0;
            } else
                AudioWeaponHitBarrel(ipos);
            break;
        }
        break;
    case 4:
        ENEMY_ITEM_FLAGS(item) |= 1;
        break;
    case 5:
        if (!nodmg && ITEMDATA(item)->subtype == 0x1F) {
            res = 1;
            ip = item;
            do {
                ip->playermask |= 0xF;
                ip = ITEM_DATA_NEXT(ip);
            } while (ip);
        }
        break;
    }
    if (hit) {
        idx = AddItemHitCol(ipos, dmgtype, kill);
        if (idx >= 0)
            MBTreeSetZMod(Effects[idx].node, data->rad * -64.0f, 1);
    }
    return res;
}

void HealItem(struct item *item, struct player *pp, float frac)
{
    int lv = pp->lv;
    int fx = -1;
    int pclass = pp->type & 3;
    int help = -1;
    struct iteminfo_row *info = INFO(item);
    struct iteminfo_row *cinfo;
    struct atreeheader *header;

    switch (info->type) {
    case 1:
        switch (info->subtype) {
        case 3:
            if (pclass != 2)
                return;
            if (ITEM_DATA_AMT(item) <= -100) {
                if (lv < 50)
                    return;
                ReplaceItemAtree(item, lbl_00BD12C4, lbl_0011EA28);
                ITEM_DATA_AMT(item) = 100;
                fx = 0x2F;
                help = 0x90;
            } else if (ITEM_DATA_AMT(item) < 0) {
                if (lv < 25)
                    return;
                ReplaceItemAtree(item, lbl_00BD12C4, lbl_0011EA30);
                ITEM_DATA_AMT(item) = 50;
                fx = 0x2F;
                help = 0x8F;
            } else
                return;
            break;
        case 1:
            if (pclass != 0 || ITEM_DATA_AMT(item) > 10)
                return;
            if (lv >= 50) {
                ReplaceItemAtree(item, lbl_00BD12C4, lbl_0011EA38);
                ITEM_DATA_AMT(item) = 200;
                fx = 0x30;
                help = 0x8C;
            } else if (lv >= 25) {
                ReplaceItemAtree(item, lbl_00BD12C4, lbl_0011EA44);
                ITEM_DATA_AMT(item) = 100;
                fx = 0x30;
                help = 0x8B;
            } else
                return;
            break;
        default:
            return;
        }
        break;
    case 2:
        if (ITEM_DATA_KIND(item) < 0)
            return;
        cinfo = &((struct iteminfo_row *)WorldInfo.iteminfo)[ITEM_DATA_KIND(item)];
        switch (cinfo->type) {
        case 1:
        switch (cinfo->subtype) {
        case 3:
            if (item->action > 0 || pclass != 2)
                return;
            if (cinfo->value <= -100) {
                if (lv < 50)
                    return;
                ITEM_DATA_KIND(item) = FindInfoIndex(1, 3, lbl_0011EA54);
                fx = 0x2F;
                help = 0x90;
            } else if (cinfo->value < 0) {
                if (lv < 25)
                    return;
                ITEM_DATA_KIND(item) = FindInfoIndex(1, 3, lbl_0011EA5C);
                fx = 0x2F;
                help = 0x8F;
            } else
                return;
            break;
        case 1:
            if (pclass != 0 || cinfo->value > 10)
                return;
            if (lv >= 50) {
                if (info->subtype != 0x2B)
                    ReplaceItemAtree(item, lbl_00BD4880, lbl_0011EA64);
                ITEM_DATA_SHORT8(item) = 200;
                if (item->action == 0) {
                    ITEM_DATA_SHORT8(item) = 200;
                    ITEM_DATA_KIND(item) = FindInfoIndex(1, 1, lbl_0011EA6C);
                } else
                    ITEM_DATA_AMT(item) = 200;
                fx = 0x30;
                help = 0x8C;
            } else if (lv >= 25) {
                if (info->subtype != 0x2B)
                    ReplaceItemAtree(item, lbl_00BD4880, lbl_0011EA78);
                if (item->action == 0) {
                    ITEM_DATA_SHORT8(item) = 100;
                    ITEM_DATA_KIND(item) = FindInfoIndex(1, 1, lbl_0011EA80);
                } else
                    ITEM_DATA_AMT(item) = 100;
                fx = 0x30;
                help = 0x8B;
            } else
                return;
            break;
        default:
            return;
        }
        break;
        default:
            return;
        }
        break;
    case 10:
        switch (info->subtype) {
        case 0x29:
        case 0x2B:
            return;
        }
        if (pclass != 3)
            return;
        if (lv >= 50) {
            DamageItem(item, 9999.0f, 0, pp->index);
            help = 0x92;
        } else {
            ITEM_DATA_SHORT2(item) = 4;
            help = 0x91;
        }
        break;
    case 8:
        if (pclass != 1)
            return;
        if (lv >= 50) {
            if (!item->active)
                return;
            sprintf(tbuf_00136210, lbl_0011EA90, info->desc);
            header = AtreeMatchAnyHeader(tbuf_00136210, 0);
            if (header) {
                ReplaceItemAtreeHeader(item, header);
                item->action = 0;
                item->daction = 0;
                item->active = 0;
            } else
                DeleteItem(item, 0);
            help = 0x8E;
            fx = 0x31;
        } else {
            if (item->activetime < 0x21C)
                fx = 0x31;
            item->action = 0;
            item->daction = 0;
            item->activetime = 0x258;
            AnimateATree(&item->atree, 0, 3);
            help = 0x8D;
        }
        break;
    default:
        return;
    }
    if (fx >= 0)
        StartHealFx(item->objgrp.worldmat, fx);
    if (help >= 0)
        NewHelp(help, pp->index, pp->objgrp.worldmat[3]);
}

/* The item data union members (shared/item.h). */
#define CONT(ip) ((struct containerdata *)&(ip)->data)
#define TRIG(ip) ((struct triggerdata *)&(ip)->data)
#define EXIT(ip) ((struct exitdata *)&(ip)->data)
#define ROT(ip) ((struct rotdata *)&(ip)->data)
#define SND(ip) ((struct sounddata *)&(ip)->data)
#define OBS(ip) ((struct obsticledata *)&(ip)->data)
#define PWR(ip) ((struct powerupdata *)&(ip)->data)

extern int lbl_00BD4C18;                 /* end of stage */
extern int lbl_00BD4C40;                 /* StopTime */
extern int lbl_00BD48F4;                 /* DoRockFly */
extern int lbl_00BD48FC;                 /* DidRockFly */
extern int lbl_00BD4AD0;                 /* attn_area */
extern int lbl_00BD4884;                 /* attn_change_now */
extern float lbl_00BD4B94;               /* WldBtm */
extern int lbl_00134218;
extern int lbl_00BEBF98;
extern float lbl_0014E320[4];            /* the camera position */
extern float RockFlyCenter[3];
extern float rand_rot_0011E884[8];       /* ProcessItems' static rand_rot */
extern int ExitState;
extern int OnRotator;
extern int ActivePlayerMask;
extern int skip_wave;
extern float Time;
extern float CrystalActiveTime;
extern struct TRANSMITTER {
    unsigned char attract;
    unsigned char delay;
    short active;
    float pos[4];
    float pyr[4];
    struct mbnode *node;
} Transmitters[256];
void find_enemy_slot(int a, int b);
void GetObjWorldMat(struct OBJGRP *obj, float *coll_offset, float *attn_offset);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
float (*FindLookoutParam(int param))[4];
int MBTreeGetAlpha(struct mbnode *node);
void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree);
void AudioTentacle(float *pos);
void AudioRotator(int mode, float *pos);
void TowerNeedCrystalsMsg(int mask, int id);
void TowerNeedGargItemsMsg(int mask, int n);
int AnyPlayerHasAllGargItems(int n);
void ShakeCamera(int type, int delay, int time, float val, int pri);
void TriggerCameraActivate(struct worldobj *wobj, float *pos, float *pyr, int delay, int wait, int hold);
void YawMat3(float angle, float (*uv)[4]);
void add_target(struct OBJGRP *objgrp);
void del_target(struct OBJGRP *objgrp);
void SaveStage(int exitidx, int player, float *pos);
void init_got_it(void);
int DoItemSound(int s, float *pos, float rate, int lowerbg, int *tid, int *track);
void KillItemSound(int track);
float NormalVector2D(float *v);
float Random(float max);
void ExtractYPR(float (*mat)[4], float *pyr);

void ProcessItems(void)
{
    int newattnarea;
    int activetime;
    float ipos[4];
    int newattnchange;
    float idir[4];
    int i;
    int stage_start;
    struct item *item;
    int vis;

    if (game_mode == 0x8008)
        stage_start = 0;
    else if (game_mode == 0x4010)
        stage_start = lbl_00BD4CF0;
    else
        stage_start = 1;

    lbl_00BD4928++;
    lbl_00BD48F0 = 0;
    find_enemy_slot(0, -1);

    newattnarea = -1;
    newattnchange = 0;
    if (lbl_00BD4C18 == 0)
        ExitState = 0;
    if (NumInGamePlayers == 0)
        SetPlayerVars();

    for (i = 0, item = Items; i < NumItems; i++, item++) {
        int type, ispow, players, items, seq, cur, interrupt, res;
        struct atree *at;
        struct iteminfo_row *info;

        if (item->active == -1)
            continue;
        type = item->info->type;
        if (type == -1)
            continue;
        vis = ItemVisible(item);
        if (!stage_start || item->info->type == 0xA) {
            if (vis)
                item->active |= 0x4000;
            else
                item->active &= ~0x4000;
        }
        ispow = type == 1 && INFO(item)->subtype == 2;
        players = Options.players;
        items = Options.items;
        if (item->minoff == 1 || (item->minoff == 2 && (ispow || items || players))) {
            if (!vis || ispow || items || players) {
                if (!show_item(item))
                    continue;
                item->minoff = 0;
                MBTreeClearFlags(item->objgrp.node, 2, 0);
            } else {
                if (!stage_start)
                    item->minoff = 2;
                continue;
            }
        } else {
            if (item->minoff)
                continue;
            if (!show_item(item) && (!vis || items || players)) {
                item->minoff = 1;
                MBTreeSetFlags(item->objgrp.node, 2, 0);
                continue;
            }
        }
        if (!((item->active & 0x40) || vis || ((item->active & 4) && item->action > 0) ||
              (item->info->type == 2 && item->action > 0)))
            continue;
        if (item->activetime > 0)
            item->activetime -= vb_elapsed;
        if (item->active & 0x100) {
            if (item->activetime <= 0) {
                DeleteItem(item, 0);
                continue;
            }
        }
        at = &item->atree;
        if (!(item->active & 1)) {
            if (!at->root)
                continue;
            interrupt = item->action == item->daction ? 0 : 2;
            cur = item->action;
            seq = item->daction;
            if (item->info->type == 5) {
                if (cur == 0) {
                    if (seq == 2)
                        seq = 1;
                } else if (cur == 2 && seq == 0)
                    seq = 3;
                interrupt = 1;
            }
            res = AnimateATree(at, seq, interrupt);
            if (res & 3)
                item->action = item->daction;
            continue;
        }
        if (at->root) {
            interrupt = 2;
            if (item->activetime <= 0) {
                if (item->active & 4) {
                    if (++item->daction >= item->atree.animinfo.numseqs) {
                        if (item->active & 2)
                            item->daction--;
                        else
                            item->daction = 0;
                    }
                }
                if (item->active & 0x80)
                    item->active &= ~1;
            }
            if (item->action == item->daction)
                interrupt = 0;
            if (AnimateATree(at, item->daction, interrupt) & 3) {
                if (!(item->active & 0x400)) {
                    int deftime;
                    info = INFO(item);
                    if (item->daction)
                        activetime = info->activeon * 2;
                    else {
                        activetime = info->activeoff * 2;
                        if (info->type == 8)
                            activetime = activetime * level_data->trap_rate;
                    }
                    deftime = (int)(item->atree.animinfo.numframes * item->atree.animinfo.seqscale + 0.5) * 2;
                    if (info->type == 8)
                        if (item->atree.animinfo.numseqs > 4)
                            if (activetime < 0)
                                deftime = activetime = 0;
                    item->activetime = GetActiveTime(activetime, deftime);
                }
                item->action = item->daction;
            }
            continue;
        }
        if (item->activetime <= 0) {
            if (item->active & 4) {
                if (!item->action || !(item->active & 2)) {
                    item->action = !item->action;
                    if (item->action)
                        activetime = INFO(item)->activeon * 2;
                    else {
                        activetime = INFO(item)->activeoff * 2;
                        if (INFO(item)->type == 8)
                            activetime = activetime * level_data->trap_rate;
                    }
                    if (activetime < 0)
                        activetime = RandInt(-activetime) + (-activetime >> 1);
                    item->activetime = activetime;
                }
            }
            if (item->active & 0x80)
                item->active &= ~1;
        }
    }

    OnRotator = -1;
    for (i = 0, item = Items; i < NumItems; i++, item++) {
        struct OBJGRP *obj;
        struct iteminfo_row *info;
        int type;

        if (item->active == -1)
            continue;
        if (item->active & 0x8100)
            continue;
        obj = &item->objgrp;
        GetObjWorldMat(obj, item->coll_offset, item->coll_offset);
        info = INFO(item);
        type = info->type;
        if (type == -1)
            continue;
        if (item->minoff)
            continue;
        if (!(type == 3 && GEN(item)->ai == 15) && !(type == 0xC && info->subtype == 2) &&
            !(item->active & 0x40) && !(item->active & 0x4000))
            continue;
        switch (type) {
        case 1: {
            int alpha;
            float dtime;
            float dpos[3];

            if (PWR(item)->nograb > 0)
                PWR(item)->nograb -= vb_elapsed;
            if (info->subtype != 15)
                break;
            if (!(item->active & 0x800))
                break;
            if (CrystalActiveTime != 0.0) {
                if (CrystalActiveTime > 0.0 && FindLookoutParam(0)) {
                    dtime = Time - CrystalActiveTime + 1.75;
                    dpos[0] = item->objgrp.worldmat[3][0] - lbl_0014E320[0];
                    dpos[2] = item->objgrp.worldmat[3][2] - lbl_0014E320[2];
                    if (fqdist(dpos[0], dpos[2]) > dtime * 15.0)
                        break;
                }
                alpha = MBTreeGetAlpha(item->objgrp.node) - 8;
                if (alpha <= 0) {
                    alpha = 0;
                    item->active &= ~0x800;
                }
                MBTreeSetAlpha(item->objgrp.node, alpha, 1);
            }
            break;
        }
        case 3: {
            struct gendata *gen = GEN(item);
            int onscreen = item->active & 0x4000;
            int max;
            float rad;
            int e;
            struct enemy *ep;

            if (Options.gen_active <= 1)
                break;
            if (Options.gen_active == 2)
                break;
            if (gen->strength <= 0 || gen->etype == -1)
                break;
            max = gen->maxenemies;
            if (gen->ai == 15) {
                generate_single(item, 15, 0);
                break;
            }
            if (gen->numenemies >= max)
                break;
            ipos[0] = item->objgrp.coll_pos[0];
            ipos[1] = item->objgrp.coll_pos[1];
            ipos[2] = item->objgrp.coll_pos[2];
            if (!generate_now(item, ipos, max, onscreen))
                break;
            rad = INFO(item)->rad;
            idir[0] = item->objgrp.worldmat[2][0];
            idir[1] = item->objgrp.worldmat[2][1];
            idir[2] = item->objgrp.worldmat[2][2];
            if (gen->ai == 12 && gen->num_generated >= 3) {
                gen->num_generated -= 3;
                gen->flags = 0;
            }
            e = generate_enemy(ipos, gen->etype, gen->strength, idir, rad, gen->ai, item,
                               onscreen ? 0 : -1);
            if (e < 0)
                break;
            ep = &enemies[e];
            did_generate(item, max);
            ep->birth_style = 0;
            ep->ang = ep->genang_offset + gen->ang;
            ep->ang = WRAPANG(ep->ang);
            ep->angbak = ep->ang;
            ep->birth_pos[0] = ep->objgrp.worldmat[3][0];
            ep->birth_pos[1] = ep->objgrp.worldmat[3][1];
            ep->birth_pos[2] = ep->objgrp.worldmat[3][2];
            ep->pyr[0] = 0.0f;
            ep->pyr[1] = ep->ang;
            ep->pyr[2] = 0.0f;
            if (gen->ai == 12)
                place_logic12(gen, e);
            else if (gen->ai == 13)
                place_logic13(gen, e);
            else if (gen->ai == 14)
                place_logic14(gen, e);
            else {
                gen->numenemies++;
                gen->num_generated++;
            }
            break;
        }
        case 8:
            if (lbl_00BD4C40) {
                item->action = 0;
                item->daction = 0;
                item->atree.animinfo.animseq = 0;
                item->activetime = 30;
            } else if (!item->paction && item->action == 1) {
                if (info->subtype == 4) {
                    float dx = lbl_00BEB70C[0] - item->objgrp.worldmat[3][0],
                          dy = lbl_00BEB710 - item->objgrp.worldmat[3][1],
                          dz = lbl_00BEB714 - item->objgrp.worldmat[3][2];
                    if (sqrt(dx * dx + dy * dy + dz * dz) < 40.0)
                        AudioTentacle(item->objgrp.worldmat[3]);
                }
            }
            item->paction = item->action;
            break;
        case 2: {
            struct containerdata *cont = CONT(item);
            float pyr[3];
            float scale;
            float amt;
            struct mbnode *node;
            int j;

            if (item->action == 0) {
                if (cont->timer > 0) {
                    pyr[0] = 0.0f;
                    pyr[1] = cont->yaw;
                    pyr[2] = 0.0f;
                    cont->timer -= vb_elapsed;
                    if (cont->timer <= 0)
                        cont->timer = 0;
                    else {
                        pyr[0] = ((cont->timer + 4) & 8) ? -(PI / 60) : PI / 60;
                        pyr[0] = WRAPANG(pyr[0]);
                        pyr[1] += (cont->timer & 8) ? PI / 45 : -(PI / 45);
                        pyr[1] = WRAPANG(pyr[1]);
                    }
                    CreateYPRMatrix(item->objgrp.worldmat, pyr);
                    UpdateObjWorldMat(&item->objgrp);
                }
            }
            if (cont->contents && item->atree.root && INFO(item)->subtype != 0x2C) {
                node = cont->contents->objgrp.node;
                if (item->action < 2) {
                    if (item->action == 0)
                        scale = 0.2f;
                    else if (item->atree.animinfo.numframes > 1)
                        scale = (item->atree.animinfo.frame + 1.0) / item->atree.animinfo.numframes * 0.8 + 0.2;
                    else
                        scale = 1.0f;
                    MBTreeSetFlags(node, 8, 0);
                    node->scale[2] = node->scale[1] = node->scale[0] = scale;
                } else
                    MBTreeClearFlags(node, 8, 0);
            }
            if (item->action != 2)
                break;
            if (INFO(item)->subtype == 0x2C) {
                amt = level_data->trap_damage * 50.0;
                ipos[0] = item->objgrp.coll_pos[0];
                ipos[1] = item->objgrp.coll_pos[1];
                ipos[2] = item->objgrp.coll_pos[2];
                StartExplosion(item->objgrp.worldmat, amt, 0x1D);
                AudioBarrelExplode(ipos);
                DeleteItem(item, 0);
                NewHelp(0x89, -1, 0);
            } else if (!cont->contents) {
                if (INFO(item)->subtype != 0x2B && INFO(item)->subtype != 0x2F)
                    DeleteItem(item, 0);
            }
            for (j = 0; j < 25; j++) {
                if (enemies[j].guard_closest == j) {
                    enemies[j].guard_mode = 0;
                    enemies[j].guard_closest = -1;
                    enemies[j].guard_dist = 100000.0f;
                }
            }
            break;
        }
        case 4:
            ProcessEnemyItem(item, &ipos, &idir);
            break;
        case 5: {
            struct triggerdata *trig = TRIG(item);
            struct worldobj *target;
            struct item *ip;
            int subtype, triggerflags, oldaction, pmask, n, p, cur;
            int mask;

            subtype = info->subtype;
            oldaction = item->daction;
            pmask = 0;
            if (item->active & 0x400)
                break;
            if (trig->idletime > 0)
                trig->idletime -= vb_elapsed;
            target = trig->target;
            if (trig->flags & 0x40) {
                if (trig->id < 100) {
                    if (item->playermask && !AnyPlayerHasAllCrystals(trig->id)) {
                        TowerNeedCrystalsMsg(item->playermask, trig->id);
                        item->playermask = 0;
                    }
                } else {
                    n = trig->id - 101;
                    if (item->playermask && !AnyPlayerHasAllGargItems(n)) {
                        if (n < 3)
                            TowerNeedGargItemsMsg(item->playermask, n);
                        item->playermask = 0;
                    }
                }
                for (ip = item; ip; ip = TRIG(ip)->next)
                    ip->playermask = item->playermask;
            }
            if (item->playermask) {
                if (trig->flags & 0x100) {
                    mask = ~0xF;
                    for (p = 0; p < 4; p++) {
                        if (players[p].state == 1) {
                            struct worldobj *w = players[p].floor_wobj;
                            if (w == target || (w && w->parent == target))
                                mask |= 1 << p;
                        }
                    }
                    item->playermask &= mask;
                }
                pmask = item->playermask;
            }
            triggerflags = trig->flags;
            if (triggerflags & 0x400) {
                if (pmask != ActivePlayerMask) {
                    item->playermask = 0;
                    pmask = 0;
                    if (target)
                        target->flags &= ~0x4000000;
                } else if (target)
                    target->flags |= 0x4000000;
            }
            if (target) {
                if (triggerflags & 1) {
                    if (pmask) {
                        if ((target->triggerstate & 0xF0) == 0x20)
                            target->triggerstate &= 0xF;
                        item->daction = 2;
                    } else
                        item->daction = (target->triggerstate & 0x20) ? 0 : 2;
                } else if (triggerflags & 2) {
                    if (pmask) {
                        if (!(target->triggerstate & 0xF0)) {
                            target->triggerstate &= 0xF;
                            target->triggerstate |= 0x20;
                        }
                        item->daction = 2;
                    } else
                        item->daction = (target->triggerstate & 0x20) ? 2 : 0;
                    if (subtype == 0x17 && !(game_mode & 0x8000))
                        NewHelp(5, -1, item->objgrp.attn_pos);
                } else if (triggerflags & 4) {
                    if (pmask) {
                        cur = target->triggerstate & 0xF;
                        if (!(target->triggerstate & 0x10)) {
                            if ((cur | pmask) > cur) {
                                target->triggerstate &= 0xF0;
                                target->triggerstate |= pmask;
                            }
                            if (trig->idletime <= 0) {
                                target->triggerstate = ((target->triggerstate & 0xF0) ^ 0x20) | pmask;
                                trig->idletime = 120;
                            }
                        } else
                            trig->idletime = 120;
                        item->daction = 2;
                    } else {
                        item->daction = 0;
                        if (triggerflags & 0x800)
                            trig->idletime = NumInGamePlayers * 60 - 60;
                    }
                } else {
                    if (pmask) {
                        target->triggerstate = pmask | 0x20;
                        item->daction = 2;
                    } else
                        item->daction = (target->triggerstate & 0x20) ? 2 : 0;
                }
            } else if (triggerflags & 4)
                item->daction = pmask ? 2 : 0;
            else if (pmask)
                item->daction = 2;
            if (item->daction && !oldaction) {
                if (triggerflags & 0x1000)
                    ShakeCamera(0, 0, 180, 0.1f, 100);
                if (triggerflags & 0x2000)
                    ActivateNearestEnemy(item->objgrp.worldmat[3]);
                if (trig->camid >= 0 && pmask) {
                    struct TRANSMITTER *tr = &Transmitters[trig->camid];
                    TriggerCameraActivate(target, tr->pos, tr->pyr, tr->delay, 30, 0);
                }
            }
            item->atree.animinfo.repeat = 0;
            if (lbl_00134218)
                break;
            if (trig->flags & 0xC0)
                break;
            if (item->playermask & 0xF)
                item->playermask &= 0xF0;
            else
                item->playermask = 0;
            break;
        }
        case 0xC: {
            struct worldobj *target;
            float dang;

            target = ROT(item)->target;
            if (info->subtype == 0) {
                if (!target)
                    break;
                if (lbl_00BEBF98 && (target->flags & 4))
                    break;
                dang = (unsigned int)vb_elapsed * ROT(item)->speed;
                item->daction = 2;
                if (target->nodeptr) {
                    target->flags &= ~1;
                    YawMat3(dang, target->nodeptr->mat);
                }
            } else if (info->subtype == 2) {
                if (!target)
                    break;
                if (!(item->active & 1) || (item->active & 0x1000))
                    break;
                if ((ROT(item)->speed >= 0.0f && ROT(item)->curang >= ROT(item)->delta) ||
                    (ROT(item)->speed < 0.0f && -ROT(item)->delta >= ROT(item)->curang)) {
                    AudioRotator(2, target->nodeptr->mat[3]);
                    item->active |= 0x1000;
                    item->daction = 2;
                    break;
                }
                AudioRotator(0, target->nodeptr->mat[3]);
                dang = (unsigned int)vb_elapsed * ROT(item)->speed;
                ROT(item)->curang += dang;
                item->daction = 2;
                if (target->nodeptr) {
                    target->flags &= ~1;
                    YawMat3(dang, target->nodeptr->mat);
                }
            } else if (info->subtype == 1) {
                if (!target)
                    break;
                if (NumInGamePlayers > 1 && OnWobj(target, 0)) {
                    add_target(obj);
                    OnRotator = i;
                } else
                    del_target(obj);
            }
            break;
        }
        case 9: {
            int subtype = info->subtype;
            int mask = 0, cnt = 0, p;

            if (subtype == 0x32) {
                if (EXIT(item)->onexit && skip_wave < 3 && !(item->active & 1)) {
                    for (p = 0; p < 4; p++)
                        if (EXIT(item)->onexit & (1 << p))
                            break;
                    item->active |= 1;
                    skip_wave = (EXIT(item)->wave & 0xFF) + 3;
                    SaveStage(i, p, players[p].objgrp.worldmat[3]);
                    init_got_it();
                }
                break;
            }
            for (p = 0; p < 4; p++)
                if (players[p].state == 1 || players[p].state == 4 || players[p].state == 5)
                    mask |= 1 << p;
            item->active = (item->active & ~0x400) | 1;
            for (p = 0; p < 4; p++)
                if (players[p].state == 5)
                    cnt++;
            if (cnt)
                ExitState = 15;
            else if (mask && EXIT(item)->onexit == mask) {
                if (item->daction == 0)
                    item->activetime = 0;
                if (item->activetime <= 0 && item->daction < 4)
                    item->daction++;
                if (item->action < 4)
                    EXIT(item)->onexit = 0;
                if (item->action == 4 && item->activetime <= 0) {
                    for (p = 0; p < 4; p++)
                        if (players[p].state == 4)
                            break;
                    /* The original is an if/else storing 15 (its ebx) or 14;
                     * with cl's immediates that overruns the unit by 16
                     * bytes, so the ternary (a setcc) keeps it inside. */
                    ExitState = p >= 4 ? 15 : 14;
                } else
                    ExitState = item->action + 10;
            } else if (EXIT(item)->onexit) {
                if (item->activetime <= 0) {
                    if (item->daction < 3)
                        item->daction++;
                    else if (item->daction > 3)
                        item->daction = 0;
                }
                EXIT(item)->onexit = 0;
                if (item->action > ExitState)
                    ExitState = item->action;
                item->paction = 2;
            } else {
                if (item->action > 0) {
                    if (item->activetime <= 0) {
                        if (item->daction < 4)
                            item->daction++;
                        else
                            item->daction = 0;
                    } else if (item->action == 3) {
                        item->activetime = 0;
                        item->daction = 4;
                        item->action = 4;
                    }
                }
                EXIT(item)->onexit = 0;
                if (item->action > ExitState)
                    ExitState = item->action;
                item->paction = 0;
            }
            if (item->action == 3) {
                if (item->paction == 2)
                    item->activetime = 45;
                item->active |= 0x400;
            }
            if (item->daction == 3 || item->daction <= 1)
                item->atree.animinfo.repeat = 1;
            else
                item->atree.animinfo.repeat = 0;
            item->paction = item->action;
            break;
        }
        case 0xD: {
            struct sounddata *snd = SND(item);
            float rate;
            float rad;
            float dist;
            int act;

            rad = snd->radius;
            if (snd->parent)
                GetWorldMat(snd->parent, item->objgrp.worldmat, 0);
            dist = DistanceToClosestPlayer(item->objgrp.worldmat[3]);
            if (snd->musicarea > 0) {
                if (dist < rad) {
                    if (snd->musicarea - 1 > newattnarea) {
                        newattnarea = snd->musicarea - 1;
                        newattnchange = snd->fade;
                    }
                }
                break;
            }
            if (dist < rad || rad <= 2.0)
                rate = 1.0f;
            else
                rate = (rad * 1.5 - dist) * 2 / rad;
            if (rate > 0.0f || snd->active < 0) {
                int track, tid;
                act = snd->active;
                tid = 0;
                track = 0;
                if (act < 0)
                    tid = -act;
                else if (act)
                    track = act;
                DoItemSound(snd->sound, item->objgrp.worldmat[3], rate, snd->fade, &tid, &track);
                if (track)
                    snd->active = track;
                else if (tid)
                    snd->active = -tid;
                else
                    snd->active = 0;
            } else if (snd->active > 0) {
                KillItemSound(snd->active);
                snd->active = 0;
            }
            break;
        }
        case 0xA: {
            struct obsticledata *ob = OBS(item);
            float dpos[3];
            float dpitch;
            float pyr[3];
            float droll;
            int subtype, alpha, help;

            if (ob->flash > 1) {
                if (ob->timer < 30) {
                    MBTreeSetAltTex(item->objgrp.node, -2, WorldInfo.whitetex, 0);
                    MBTreeSetFlags(item->objgrp.node, 0x4000, 1);
                } else {
                    MBTreeSetAltTex(item->objgrp.node, -1, 0, 0);
                    MBTreeClearFlags(item->objgrp.node, 0x4000, 1);
                }
                ob->timer += vb_elapsed;
                if (ob->timer > 60) {
                    ob->timer = 0;
                    ob->flash--;
                    if (ob->flash == 1)
                        ob->flash = 0;
                }
            } else if (ob->flash == 1) {
                MBTreeSetAltTex(item->objgrp.node, -2, WorldInfo.whitetex, 0);
                MBTreeSetFlags(item->objgrp.node, 0x4000, 1);
                ob->flash = 0;
                ob->timer = 0;
            } else {
                MBTreeSetAltTex(item->objgrp.node, -1, 0, 0);
                MBTreeClearFlags(item->objgrp.node, 0x4000, 1);
            }
            subtype = item->info->info.raw[0];
            switch (subtype) {
            case 0x2C:
            case 0x2D:
                if (item->action == 1) {
                    if (item->activetime < 0x68) {
                        alpha = 256 - (int)((item->activetime - 16) * 2.83);
                        if (alpha > 255)
                            alpha = 255;
                        MBTreeSetAlpha(item->objgrp.node, alpha, 1);
                    }
                } else if (item->action == 2) {
                    if (distance_to_closest_player(item->objgrp.coll_pos) <= 9.0) {
                        help = subtype == 0x2C ? 0x2C : 0x2D;
                        NewHelp(help, -1, item->objgrp.attn_pos);
                    }
                    DeleteItem(item, 0);
                }
                break;
            case 0x33:
                if (lbl_00BD48F4 != lbl_00BD48FC) {
                    switch (lbl_00BD48F4) {
                    case 1:
                        ob->vel[1] = Random(10.0f) + 20.0;
                        break;
                    case 2:
                        ob->vel[1] = Random(15.0f) + 30.0;
                        break;
                    case 3:
                        dpos[0] = item->objgrp.worldmat[3][0] - RockFlyCenter[0];
                        dpos[1] = item->objgrp.worldmat[3][1] - RockFlyCenter[1];
                        dpos[2] = item->objgrp.worldmat[3][2] - RockFlyCenter[2];
                        NormalVector2D(dpos);
                        ob->vel[0] = dpos[0] * 10.0;
                        ob->vel[1] = dpos[1] * 10.0;
                        ob->vel[2] = dpos[2] * 10.0;
                        ob->vel[1] = Random(100.0f) + 50.0;
                        break;
                    }
                    item->active |= 1;
                }
            case 0x28:
            case 0x31:
            case 0x34:
            case 0x35:
                dpitch = rand_rot_0011E884[i & 7];
                droll = rand_rot_0011E884[~i & 7];
                if (!(item->active & 1))
                    break;
                ExtractYPR(item->objgrp.worldmat, pyr);
                if (item->info->info.raw[0] == 0x31) {
                    ob->vel[1] -= 1.0;
                    pyr[0] += dpitch * SPF * 0.17453292522222225;
                    pyr[2] += droll * SPF * 0.17453292522222225;
                } else if (item->info->info.raw[0] == 0x35) {
                    ob->vel[1] -= 2.0;
                    pyr[0] += dpitch * SPF * (PI / 180);
                    pyr[2] += droll * SPF * (PI / 180);
                } else {
                    ob->vel[1] -= 2.0;
                    pyr[0] += dpitch * SPF * 0.3490658504444445;
                    pyr[2] += droll * SPF * 0.3490658504444445;
                }
                CreateYPRMatrix(item->objgrp.worldmat, pyr);
                item->objgrp.worldmat[3][0] += SPF * ob->vel[0];
                item->objgrp.worldmat[3][1] += SPF * ob->vel[1];
                item->objgrp.worldmat[3][2] += SPF * ob->vel[2];
                UpdateObjWorldMat(&item->objgrp);
                if (item->objgrp.worldmat[3][1] < lbl_00BD4B94 - 200.0)
                    DeleteItem(item, 0);
                break;
            }
            break;
        }
        }
    }

    if (newattnarea >= 0 && newattnarea != lbl_00BD4AD0) {
        lbl_00BD4AD0 = newattnarea;
        lbl_00BD4884 = newattnchange;
    }
    ProcessItemWobjs();
    lbl_00BD48FC = lbl_00BD48F4;
}
