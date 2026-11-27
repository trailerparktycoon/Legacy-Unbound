/* code\game\critter.c: CritterGetNodeIdx to CritterAllocType
 * (0x31280-0x31930), CritterLoadAllTypes and CritterLoadStartNext
 * (0x31950-0x31AA0), CritterLoadDone (0x31AC0), CritterAddAnimInsts and
 * CritterInitColnodes (0x31BD0-0x31F20), and CritterInitInst to
 * _CritterNewInst (0x323B0-0x32C10), whole. Not a unit itself: critter.18.c,
 * .18b.c, .1e.c, .2a.c, .2d.c and .3b.c (and others) include it, and cc.py
 * drops the functions outside each unit's range. The statics take register
 * arguments in the original (PDB): CritterGetNodeIdx crittype and name in
 * ecx and edx, CritterInitMoves and CritterLoadFinish crittype in esi,
 * GetCritterDesc buf and desc in edx and ecx, CritterAllocType header and
 * crittype in ecx and eax, CritterAddAnimInsts initmat in ebx, CritterInitInst critter
 * and crittype in edx and eax, CritterAddShadow critter and subtype in esi
 * and ecx, CritterAddHealthMeter critter in esi, CritterInitGeo critter and
 * initmat in ecx and eax, CritterInitChild child in ebx. statics.txt
 * exports them, and symbols_manual.txt names them by their COFF names. */
#include "shared/gdl_static.h"
#include "shared/mb_node.h"
#include "game/critter.h"
#include "game/atree.h"
#include "game/glue.h"
#include "game/worldcol.h"
#include "mb/mb_model.h"
#include "shared/gauntworld.h"
#include "shared/gamedefs.h"

#include <stddef.h>
extern void *memset(void *dst, int c, size_t n);
extern void AudioEndGame(char *fmt, ...);
extern struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
extern struct mbnode *MBNewObject(int mbidx, float (*mat)[4], struct mbnode *parent,
                                  unsigned int flags);
extern int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
extern void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
extern void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
extern void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree);
extern struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                               char *prefix, unsigned int flags);
extern struct mbnode *AtreeFindNode(struct atree *atree, char *desc, int maxlen);
extern struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn);
extern void AtreeNodeSetParent(struct anode *anode, struct anode *newparent,
                               struct anode *root, int setmb);
extern void CritterInitSfx(struct crit_header *h, int idx, struct atreelist *list);
extern int HealthMeterStart(char *desc, int npieces, int width, int xl, int xr, int bg,
                            float maxhealth);
extern struct fxnode *DmgFxCircleAdd(float size, float a2, float a3,
                                     struct mbnode *parent, float *pos, int alpha);
extern struct LOOKOUT *FindClosestWaypoint(float *pos, float mindist, int any);
extern void CopyMat3(float (*src)[4], float (*dst)[4]);
extern void YawMat3(float angle, float (*uv)[4]);
extern double atan2(double y, double x);

extern unsigned __int64 AuxLevels;
extern struct level_data *level_data;
extern float unitmat[4][4];
extern struct mbnode *lbl_00BDB1B8;          /* the critters' parent node (enemy.2.c) */
extern int lbl_00BEAB44;                     /* a colnode has a type 6 destroy damage */
extern struct crit_type *lbl_00BEABE0[54];   /* the loaded types, by etype * 6 + subtype */
extern unsigned int MaxCritInsts;

/* critter.c's other globals and file statics (PDB names). */
#define NumCritterInsts lbl_00BEAB60
#define NumCritterAnimInsts lbl_00BDFCE0
#define shadowdesc lbl_0011C0D4
#define CritterNewID lbl_0011C130
extern int NumCritterInsts;
extern int NumCritterAnimInsts;
extern char *shadowdesc[3];
extern unsigned short CritterNewID;
#define NumCritterHeaders lbl_00BEAD38
#define CritterHeader lbl_00BDFBA0
#define CritterFrame lbl_00BEAB40
extern int NumCritterHeaders;
extern struct crit_header CritterHeader[4];
extern short CritterFrame;
extern int lbl_00134A90;                     /* most moves of a type so far */
extern int lbl_00134A94;                     /* most patterns */
extern int lbl_00134A98;                     /* most colnodes */
extern struct crit_desc *lbl_00134A78;       /* the desc loading now */
extern struct fileinfo *lbl_00134A7C;        /* its animation file read */

extern int sprintf(char *buf, const char *fmt, ...);
extern void FatalErrorC(const char *str, unsigned int color);
extern int AtreeHeaderFindSeq(struct atreeheader *hdr, char *name);
extern void MBOX_BGLoadModelStart(char *dir, int model);
extern int MBOX_BGLoadModelDone(void);
extern void CritterBGLoadFile(struct fileinfo *f);

/* The strings in .data. */
extern char lbl_0011C004[];                  /* the missing-sequence warning */
extern char lbl_0011C028[];                  /* "monsters/%s/%s" */
extern char lbl_0011C038[];                  /* "monsters/%s_%s" */
extern char lbl_0011C048[];                  /* "monsters/%s" */
extern char lbl_0011C054[];                  /* "%s%s" */
extern char lbl_0011C05C[];                  /* "Critter can not find atree %s" */
extern char lbl_0011C07C[];                  /* "Child critter defined before parent" */
extern char lbl_0011C0A0[];                  /* "anim" */
extern char lbl_0011C0A8[];                  /* "anim" */
extern char lbl_0011C0E0[];                  /* "Too many Critter Anim Insts: %d" */
extern char lbl_0011C100[];                  /* "Bad critter anim inst: %s" */
extern char lbl_0011C11C[];                  /* "GMETER" */
extern char lbl_0011C124[];                  /* "RED_FILLE" */
extern char lbl_0011C134[];                  /* "Too many Critter Insts: %d" */
extern char lbl_0011C150[];                  /* "No Critter type %d subtype %d loaded" */

GDL_STATIC int CritterGetNodeIdx(struct crit_type *crittype, char *name, int maxlen)
{
    int idx = -1;
    struct atreeheader *hdr = crittype->atreehdr;

    if (hdr && name && name[0] && name[1])
        idx = AtreeFindNodeIdx(ATREEHDR_NODEINFO(hdr), hdr->numnodes, name, maxlen);
    return idx;
}

/* Inlined everywhere in the XBE (the PDB lists it: header in edi, damageidx
 * in eax, list in ebx). */
static __inline void CritterInitDamage(struct crit_header *header, int damageidx,
                                       struct atreelist *list)
{
    struct crit_damage *damage;

    if (damageidx < 0)
        return;
    damage = &header->damage[damageidx];
    CritterInitSfx(header, damage->fxidx, list);
    CritterInitSfx(header, damage->loopfxidx, list);
    CritterInitSfx(header, damage->endfxidx, list);
    CritterInitSfx(header, damage->hitfxidx, list);
    if (damage->type == 6)
        lbl_00BEAB44 = 1;
}

GDL_STATIC void CritterInitMoves(struct crit_type *crittype)
{
    struct atreeheader *atreehdr = crittype->atreehdr;
    struct crit_header *header = crittype->header;
    struct crit_move *moves = &header->moves[crittype->moveidx];
    struct crit_colnode *colnodes = &header->colnodes[crittype->colnodeidx];
    int i;

    if (!atreehdr)
        return;
    if (crittype->nmoves > lbl_00134A90)
        lbl_00134A90 = crittype->nmoves;
    if (crittype->npatterns > lbl_00134A94)
        lbl_00134A94 = crittype->npatterns;
    if (crittype->ncolnodes > lbl_00134A98)
        lbl_00134A98 = crittype->ncolnodes;
    for (i = 0; i < crittype->nmoves; i++) {
        struct crit_move *m = &moves[i];

        if (m->type >= 0x30 && m->type <= 0x39)
            crittype->flags |= 0x10000;
        if (m->seqidx >= 0)
            continue;
        if (m->anim[0]) {
            m->seqidx = AtreeHeaderFindSeq(atreehdr, m->anim);
            if (m->seqidx < 0) {
                AudioEndGame(lbl_0011C004, crittype->desc->prefix, m->anim);
                m->seqidx = 0;
            }
        }
        m->nodeidx = CritterGetNodeIdx(crittype, m->colnode, 16);
        CritterInitDamage(header, m->damageidx, crittype->desc->atreelist);
        CritterInitDamage(header, m->damageidx2, crittype->desc->atreelist);
        CritterInitSfx(header, m->movefx, crittype->desc->atreelist);
        CritterInitSfx(header, m->movefx2, crittype->desc->atreelist);
    }
    for (i = 0; i < crittype->ncolnodes; i++)
        colnodes[i].nodeidx = CritterGetNodeIdx(crittype, colnodes[i].node, 16);
    CritterInitSfx(header, crittype->hit1fxidx, crittype->desc->atreelist);
    CritterInitSfx(header, crittype->hit2fxidx, crittype->desc->atreelist);
    crittype->moves = moves;
    crittype->colnodes = colnodes;
    crittype->patterns = &header->patterns[crittype->patternidx];
}

void CritterInitAllMoves(void)
{
    int h, i;

    for (h = 0; h < NumCritterHeaders; h++)
        for (i = 0; i < CritterHeader[h].ncrittypes; i++)
            CritterInitMoves(&CritterHeader[h].crittypes[i]);
}

GDL_STATIC void GetCritterDesc(char *buf, struct crit_desc *desc)
{
    int i;

    switch (desc->etype) {
    case 3:
    case 8:
        sprintf(buf, lbl_0011C028, desc->name, world_data->wavename);
        return;
    case 7:
        for (i = 0; i < 8; i++)
            if (EnemyData[i]->type == 0x20) {
                sprintf(buf, lbl_0011C038, desc->name, EnemyData[i]->desc);
                return;
            }
        return;
    default:
        sprintf(buf, lbl_0011C048, desc->name);
        return;
    }
}

GDL_STATIC void CritterLoadFinish(struct crit_type *crittype)
{
    char tdesc[0x20];
    struct crit_addanim *a;

    if (crittype->atreehdr)
        return;
    if (crittype->parenttype < 0) {
        sprintf(tdesc, lbl_0011C054, crittype->desc->prefix, crittype->suffix);
        crittype->atreehdr = AtreeMatch(crittype->desc->atreelist, tdesc, 0);
        if (!crittype->atreehdr)
            AudioEndGame(lbl_0011C05C, tdesc);
    } else {
        struct crit_type *parent = &crittype->header->crittypes[crittype->parenttype];

        crittype->atreehdr = parent->atreehdr;
        if (!parent->atreehdr)
            FatalErrorC(lbl_0011C07C, 0x800000);
    }
    for (a = crittype->addanim; a; a = a->next)
        a->atreehdr = AtreeMatch(crittype->desc->atreelist, a->desc, 1);
    crittype->headidx = CritterGetNodeIdx(crittype, crittype->headnode, 16);
    crittype->eyeidx = CritterGetNodeIdx(crittype, crittype->eyenode, 16);
    crittype->noskinfxidx = CritterGetNodeIdx(crittype, crittype->noskinfxnode, 16);
}

GDL_STATIC void CritterAllocType(struct crit_header *header, struct crit_type *crittype,
                                 int load)
{
    char tdesc[0x20];
    struct crit_desc *desc;

    crittype->header = header;
    desc = &header->critdesc[crittype->descidx];
    crittype->desc = desc;
    if (desc->model < 0) {
        GetCritterDesc(tdesc, desc);
        if (load) {
            desc->model = LoadModel(tdesc, &desc->atreelist, 0, -1);
            desc->loaded = 2;
            if (desc->atreelist) {
                InitTexMods(desc->atreelist, desc->model);
                desc->loaded = 3;
            }
        } else {
            desc->model = AllocModel(tdesc, &desc->atreelist);
            desc->loaded = 1;
        }
        desc->didcount = CritterFrame;
    }
    if (load)
        CritterLoadFinish(crittype);
    else
        crittype->atreehdr = 0;
    if (crittype->subtype >= 0)
        lbl_00BEABE0[desc->etype * 6 + crittype->subtype] = crittype;
}

void CritterLoadAllTypes(int load)
{
    int h, i;
    struct crit_header *header;

    for (h = 0; h < NumCritterHeaders; h++) {
        header = &CritterHeader[h];
        if (!header->initialized)
            continue;
        for (i = 0; i < header->ncrittypes; i++)
            CritterAllocType(header, &header->crittypes[i], load);
    }
}

int CritterLoadStartNext(void)
{
    char tbuf[0x20];
    int h, i;
    struct crit_header *header;
    struct crit_type *crittype;
    struct crit_desc *desc;

    for (h = 0; h < NumCritterHeaders; h++) {
        header = &CritterHeader[h];
        if (header->initialized != 1)
            continue;
        for (i = 0; i < header->ncrittypes; i++) {
            crittype = &header->crittypes[i];
            desc = crittype->desc;
            if (!desc)
                continue;
            switch (desc->loaded) {
            case 1:
                GetCritterDesc(tbuf, desc);
                MBOX_BGLoadModelStart(tbuf, desc->model);
                lbl_00134A78 = desc;
                lbl_00134A7C = 0;
                return 1;
            case 2:
                return 1;
            case 3:
                CritterLoadFinish(crittype);
                break;
            }
        }
        if (i == header->ncrittypes)
            header->initialized = 2;
    }
    return 0;
}

int CritterLoadDone(int blocksize)
{
    char tbuf[0x20];
    struct crit_desc *desc = lbl_00134A78;
    int done = 0;
    int size;

    if (desc->loaded == 1) {
        if (MBOX_BGLoadModelDone()) {
            desc->loaded = 2;
            GetCritterDesc(tbuf, desc);
            size = FileSize(tbuf, lbl_0011C0A0);
            if (blocksize && size > blocksize)
                size = blocksize;
            lbl_00134A7C = StartFileRead(tbuf, lbl_0011C0A8, 0, size,
                                         (char *)desc->atreelist, CritterBGLoadFile);
        }
    } else if (lbl_00134A7C) {
        if (lbl_00134A7C->done) {
            lbl_00134A7C->done = -1;
            desc->loaded = 3;
            SetupAtreeList(desc->atreelist, desc->model, -1);
            InitTexMods(desc->atreelist, desc->model);
            done = 1;
        }
    } else {
        done = 1;
    }
    return done;
}

GDL_STATIC void CritterAddAnimInsts(struct crit_inst *critter, float (*initmat)[4])
{
    struct crit_addanim *addanim;
    struct crit_animinst *animinst;
    struct crit_animinst *last;
    struct mbnode *parent;
    int i;

    for (addanim = critter->type->addanim; addanim; addanim = addanim->next) {
        for (i = 0; i < NumCritterAnimInsts; i++)
            if (!CritterAnimInsts[i].root)
                break;
        if (i >= CRIT_MAX_ANIMINSTS) {
            AudioEndGame(lbl_0011C0E0, i);
            continue;
        }
        if (i == NumCritterAnimInsts)
            NumCritterAnimInsts++;
        animinst = &CritterAnimInsts[i];
        if (!animinst)
            continue;
        if (critter->addaniminst) {
            for (last = critter->addaniminst; last->next; last = last->next)
                ;
            last->next = animinst;
        } else {
            critter->addaniminst = animinst;
        }
        if (addanim->atreehdr) {
            parent = lbl_00BDB1B8;
            if (addanim->flags & 1) {
                if (!addanim->node[0]
                    || !(parent = AtreeFindNode(&critter->atree, addanim->node, 8)))
                    parent = critter->root;
            }
            animinst->root = MBNewNode(parent, initmat, 1);
            animinst->root->mat[3][0] = addanim->offset[0];
            animinst->root->mat[3][1] = addanim->offset[1];
            animinst->root->mat[3][2] = addanim->offset[2];
            animinst->atree.root = AtreeInit(addanim->atreehdr, &animinst->atree, 0, 0x800);
            MBNodeSetParent(animinst->atree.root->node, animinst->root);
        } else {
            AudioEndGame(lbl_0011C100, addanim->desc);
        }
    }
}

/* The node of anode idx, or 0 (or the critter's root) if there is none. */
static __inline struct mbnode *CritterIdxNode(struct crit_inst *critter, int idx,
                                              struct mbnode *none)
{
    if (idx >= 0 && critter->atree.firstanode[idx].node)
        return critter->atree.firstanode[idx].node;
    return none;
}
#define CRIT_NODE(c, idx, none) CritterIdxNode(c, idx, none)

GDL_STATIC void CritterInitColnodes(struct crit_inst *critter)
{
    struct crit_type *crittype = critter->type;
    struct crit_colnode *colnode;
    struct crit_colnode_inst *cn;
    struct crit_header *header;
    struct atreelist *atreelist;
    struct crit_damage *damage;
    int idx;
    int n;
    int i;

    if (crittype->ncolnodes <= 0)
        return;
    colnode = &crittype->header->colnodes[crittype->colnodeidx];
    critter->hitnodeidx = -1;
    for (i = 0; i < crittype->ncolnodes; i++, colnode++) {
        cn = &critter->colnodes[i];
        cn->colnode = colnode;
        if (colnode->nodeidx >= 0)
            cn->mbnode = CRIT_NODE(critter, colnode->nodeidx, critter->root);
        else
            cn->mbnode = 0;
        cn->flashnode = cn->mbnode;
        if (cn->mbnode && colnode->flashnode[0]) {
            if (colnode->flashnode[0] == '-') {
                for (n = colnode->flashnode[1] - '0'; n > 0; n--)
                    cn->flashnode = cn->flashnode->parent;
            } else if (colnode->flashnode[0] == '+') {
                for (n = colnode->flashnode[1] - '0'; n > 0; n--)
                    cn->flashnode = cn->flashnode->child;
            } else {
                idx = CritterGetNodeIdx(critter->type, colnode->flashnode, 16);
                cn->flashnode = CRIT_NODE(critter, idx, critter->root);
            }
        }
        MBTreeSetZMod(cn->mbnode, colnode->zmod, 1);
        cn->flashwhite = -1;
        cn->damage = 0;
        cn->maxdamage = colnode->maxdamage * critter->health;
        header = critter->type->header;
        atreelist = critter->type->desc->atreelist;
        if (colnode->destroyidx >= 0) {
            damage = &header->damage[colnode->destroyidx];
            CritterInitSfx(header, damage->fxidx, atreelist);
            CritterInitSfx(header, damage->loopfxidx, atreelist);
            CritterInitSfx(header, damage->endfxidx, atreelist);
            CritterInitSfx(header, damage->hitfxidx, atreelist);
            if (damage->type == 6)
                lbl_00BEAB44 = 1;
        }
        if ((AuxLevels & 0x10) && Options.showpos)
            cn->dmgdbgnode = (struct mbnode *)DmgFxCircleAdd(colnode->rad, 0, 0, cn->mbnode,
                                                             colnode->offset, 0x7F);
        crittype = critter->type;
    }
}

GDL_STATIC void CritterInitInst(struct crit_inst *critter, struct crit_type *crittype)
{
    int i;

    critter->type = crittype;
    critter->state = 0;
    critter->move = -1;
    critter->dmove = 0;
    critter->pattern = -1;
    critter->dpattern = -1;
    critter->patidx = -1;
    critter->tgtpidx = -1;
    critter->dtgtpidx = -1;
    critter->grabpidx = -1;
    critter->killfxidx = -1;
    critter->flashwhite = -1;
    critter->addambient = 0;
    critter->freezetex = -1;
    critter->freezetime = 0;
    critter->blindtime = 0;
    critter->maxfballtime = 0;
    critter->moverad = 0;
    critter->health = level_data->ene_health * crittype->health;
    for (i = 0; i < 4; i++) {
        critter->playerDamage[i].f[0] = 0;
        critter->playerDamage[i].f[1] = 0;
        critter->playerDamage[i].f[2] = 0;
        critter->playerDamage[i].f[3] = 0;
    }
#ifdef _MSC_VER
    ((int *)critter->fxhitidx)[0] = -1; /* all four -1, as two words */
    ((int *)critter->fxhitidx)[1] = -1;
#else
    memset(critter->fxhitidx, 0xFF, sizeof(critter->fxhitidx));
#endif
    if (crittype->nmoves > 0)
        memset(critter->movetime, 0, crittype->nmoves * sizeof(float));
    if (crittype->npatterns > 0)
        memset(critter->patterntime, 0, crittype->npatterns * sizeof(float));
    if (crittype->ncolnodes > 0)
        memset(critter->colnodes, 0, crittype->ncolnodes * sizeof(struct crit_colnode_inst));
}

GDL_STATIC void CritterAddShadow(struct crit_inst *critter, int subtype)
{
    int model;

    model = critter->type->desc->model;
    if (subtype > 2)
        subtype = 1;
    model = MBOX_FindObject_Sub(shadowdesc[subtype], model, model, 1);
    critter->shadow = MBNewObject(model, unitmat, 0, 0x880);
    critter->shadow->mat[3][0] = critter->objgrp.worldmat[3][0];
    critter->shadow->mat[3][1] = critter->objgrp.worldmat[3][1];
    critter->shadow->mat[3][2] = critter->objgrp.worldmat[3][2];
    critter->shadow->zsort_add = 3.0f;
    critter->shadow->zmod = -32;
}

GDL_STATIC void CritterAddHealthMeter(struct crit_inst *critter)
{
    short meteridx = -1;
    struct crit_type *crittype = critter->type;
    struct atreeheader *hdr;
    struct atree *geometer;

    if (crittype->flags & 4)
        meteridx = HealthMeterStart(crittype->suffix, crittype->meternpieces,
                                             crittype->meterwidth, crittype->meterbordl,
                                             crittype->meterbordr,
                                             ((unsigned int)crittype->flags >> 3) & 1,
                                             critter->health);
    critter->meteridx = meteridx;
    if (crittype->flags & 0x800) {
        hdr = AtreeMatch(critter->type->desc->atreelist, lbl_0011C11C, 1);
        if (hdr) {
            geometer = &critter->geometer;
            geometer->root = AtreeInit(hdr, geometer, 0, 0x800);
            MBNodeSetParent(geometer->root->node, critter->objgrp.node);
            MBTreeSetFlags(geometer->root->node, 0x2000000, 0);
            geometer->root->node->mat[3][0] += critter->type->meterdelta[0];
            geometer->root->node->mat[3][1] += critter->type->meterdelta[1];
            geometer->root->node->mat[3][2] += critter->type->meterdelta[2];
            critter->geometer_bar = AtreeFindNode(geometer, lbl_0011C124, 9);
        }
    }
}

GDL_STATIC void CritterInitGeo(struct crit_inst *critter, float (*initmat)[4], int subtype)
{
    struct crit_type *crittype;
    int mbflags;

    mbflags = 0;
    crittype = critter->type;
    critter->objgrp.node = MBNewNode(lbl_00BDB1B8, unitmat, 1);
    critter->curyaw = critter->inityaw = (float)atan2(initmat[2][0], initmat[2][2]);
    CopyMat3(unitmat, critter->objgrp.worldmat);
    critter->objgrp.worldmat[3][0] = initmat[3][0];
    critter->objgrp.worldmat[3][1] = initmat[3][1];
    critter->objgrp.worldmat[3][2] = initmat[3][2];
    YawMat3(critter->curyaw, critter->objgrp.worldmat);
    if (!(crittype->flags & 0x1000))
        mbflags = 0x800;
    critter->atree.root = AtreeInit(crittype->atreehdr, &critter->atree, 0, mbflags);
    critter->root = critter->atree.root->node;
    MBNodeSetParent(critter->atree.root->node, critter->objgrp.node);
    if (crittype->flags & 1)
        CritterAddShadow(critter, subtype);
    critter->headnode = CRIT_NODE(critter, crittype->headidx, 0);
    if ((crittype->flags & 0x10) && critter->headnode && critter->headnode->parent)
        critter->headnode = critter->headnode->parent;
    critter->eyenode = CRIT_NODE(critter, crittype->eyeidx, 0);
    critter->noskinfxnode = CRIT_NODE(critter, crittype->noskinfxidx, 0);
    if (FloorCollide(critter->objgrp.worldmat[3], 0, 5.0f, 4.0f, -1000.0f, 0, 2)) {
        critter->objgrp.worldmat[3][1] = floor_col.mat[3][1] + crittype->y_offset;
        if (critter->shadow) {
            CopyMat3(floor_col.mat, critter->shadow->mat);
            critter->shadow->mat[3][0] = critter->objgrp.worldmat[3][0];
            critter->shadow->mat[3][1] = critter->objgrp.worldmat[3][1];
            critter->shadow->mat[3][2] = critter->objgrp.worldmat[3][2];
            critter->shadow->mat[3][1] = floor_col.mat[3][1];
        }
    } else {
        critter->objgrp.worldmat[3][1] += crittype->y_offset;
    }
    CopyMat4(critter->objgrp.worldmat, critter->objgrp.node->mat);
    UnparentMatrix(critter->objgrp.node->mat, critter->objgrp.node->parent);
    CopyMat3(critter->objgrp.worldmat, critter->initmat);
    critter->initpos[0] = critter->objgrp.worldmat[3][0];
    critter->initpos[1] = critter->objgrp.worldmat[3][1];
    critter->initpos[2] = critter->objgrp.worldmat[3][2];
    WorldVector(crittype->coll, critter->objgrp.coll_pos, critter->objgrp.worldmat);
    critter->objgrp.coll_pos[0] = critter->objgrp.worldmat[3][0] + critter->objgrp.coll_pos[0];
    critter->objgrp.coll_pos[1] = critter->objgrp.coll_pos[1] + critter->objgrp.worldmat[3][1];
    critter->objgrp.coll_pos[2] += critter->objgrp.worldmat[3][2];
    critter->objgrp.attn_pos[0] = critter->objgrp.worldmat[3][0];
    critter->objgrp.attn_pos[1] = crittype->y_attn + critter->objgrp.worldmat[3][1];
    critter->objgrp.attn_pos[2] = critter->objgrp.worldmat[3][2];
    critter->movenode = critter->root;
    GetWorldMat(critter->root, critter->nodemat, 0);
    if (critter->type->movecenter[1] < 999.0f) {
        critter->movecenter[0] = critter->type->movecenter[0];
        critter->movecenter[1] = critter->type->movecenter[1];
        critter->movecenter[2] = critter->type->movecenter[2];
    } else {
        critter->movecenter[0] = critter->initpos[0];
        critter->movecenter[1] = critter->initpos[1];
        critter->movecenter[2] = critter->initpos[2];
    }
}

GDL_STATIC void CritterInitChild(struct crit_inst *child, struct crit_inst *root)
{
    struct crit_type *crittype = child->type;
    struct atreeheader *hdr = root->type->atreehdr;

    child->atree = root->atree;
    child->atree.root = &root->atree.firstanode[AtreeFindNodeIdx(
        ATREEHDR_NODEINFO(hdr), hdr->numnodes, crittype->rootnode, 16)];
    AtreeNodeSetParent(child->atree.root, 0, 0, 0);
    child->root = child->atree.root->node;
    child->headnode = CRIT_NODE(child, crittype->headidx, 0);
    if ((crittype->flags & 0x10) && child->headnode && child->headnode->parent)
        child->headnode = child->headnode->parent;
    child->eyenode = CRIT_NODE(child, crittype->eyeidx, 0);
    child->noskinfxnode = CRIT_NODE(child, crittype->noskinfxidx, 0);
}

GDL_STATIC struct crit_inst *CritterEmptyInst(void)
{
    struct crit_inst *critter;
    int i;

    for (i = 0; i < NumCritterInsts; i++)
        if (!CritterInsts[i].type)
            break;
    if (i >= 16) {
        AudioEndGame(lbl_0011C134, i);
        return 0;
    }
    if (i == NumCritterInsts) {
        NumCritterInsts++;
        if (NumCritterInsts > (int)MaxCritInsts)
            MaxCritInsts = NumCritterInsts;
    }
    critter = &CritterInsts[i];
    memset(critter, 0, sizeof(*critter));
    CritterInsts[i].id = CritterNewID;
    critter->index = i;
    if (++CritterNewID > 0xFFF)
        CritterNewID = 1;
    return critter;
}

struct crit_inst *CritterNewInst(int etype, int subtype, float (*initmat)[4])
{
    struct crit_inst *parent;
    struct crit_type *crittype;
    struct crit_type *childtype;
    struct crit_inst *child;
    struct crit_inst *critter;
    int i;

    crittype = lbl_00BEABE0[etype * 6 + subtype];
    if (!crittype) {
        AudioEndGame(lbl_0011C150, etype, subtype);
        return 0;
    }
    if (!crittype->atreehdr)
        return 0;
    critter = CritterEmptyInst();
    if (!critter)
        return 0;
    CritterInitInst(critter, crittype);
    CritterInitGeo(critter, initmat, subtype);
    CritterAddAnimInsts(critter, critter->objgrp.worldmat);
    CritterInitColnodes(critter);
    CritterAddHealthMeter(critter);
    parent = critter;
    critter->nkids = 0;
    for (i = crittype->childtype; i >= 0; i = childtype->childtype) {
        childtype = &crittype->header->crittypes[i];
        child = CritterEmptyInst();
        CritterInitInst(child, childtype);
        CritterInitChild(child, critter);
        CritterInitColnodes(child);
        CritterAddHealthMeter(child);
        parent->child = child;
        child->parent = critter;
        parent = child;
        critter->nkids++;
    }
    if (critter->type->desc->etype == 8)
        critter->waypoint = FindClosestWaypoint(critter->objgrp.worldmat[3], 10.0f, 0);
    return critter;
}
