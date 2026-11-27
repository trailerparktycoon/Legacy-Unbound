/* code\game\atree.c, a run: AtreeFindMbidxNode to AnimateATreeFrame
 * (0x16550-0x16D40). */
#include <string.h>
#include "game/atree.h"
#include "shared/fakelib.h"

void *AllocMem(int amount);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);

/* atree.c file statics, still in the src/bss unit while asm uses them. */
extern struct anode *AtreeNodeList;
extern struct animdata *AnimDataList;
extern int AtreeNumNodes;
extern int AtreeNodeFirstFree;
extern int AnodeMax;
extern int AnimDataNum;
extern int AnimDataFirstFree;
extern int AnimDataMax;
extern int NumAtreeList;
extern int atree_count[8];
extern struct anode *AtreeNodeListLock[8];
extern struct animdata *AtreeDataListLock[8];
/* Communal (PDB 0xC5DF60, +0x70380). */
extern struct atreelist *AtreeListList[24];

/* "...node not found" debug format (.rdata). */
extern char lbl_00117248[];

struct anode *AtreeFindMbidxNode(struct anode *anode, int mbidx)
{
    struct anode *found;
    if (anode == 0)
        return 0;
    do {
        if (anode->node && anode->node->index == mbidx)
            return anode;
        if (anode->child) {
            found = AtreeFindMbidxNode(anode->child, mbidx);
            if (found)
                return found;
        }
        anode = anode->next;
    } while (anode);
    return 0;
}

void AnimFixPos(struct anode *child, struct anode *parent, struct animinfo *info)
{
    float delta[3];
    struct animdata *anim;
    if (child) {
        WorldVector(child->node->mat[3], delta, parent->node->mat);
        delta[1] = 0.0f;
        parent->node->mat[3][0] += delta[0];
        parent->node->mat[3][1] += delta[1];
        parent->node->mat[3][2] += delta[2];
        child->node->mat[3][0] = 0.0f;
        child->node->mat[3][2] = 0.0f;
        if (child->type == 1) {
            child->data.anim->ppos[0] = 0.0f;
            child->data.anim->ppos[2] = 0.0f;
            child->data.anim->xpos[0] = 0.0f;
            child->data.anim->xpos[2] = 0.0f;
        }
    }
    info->setpanim = 1;
}

static void AtreeSetEmpty(void)
{
    int i, n;
    struct anode *a;
    struct animdata *d;
    a = AtreeNodeList;
    if (a) {
        n = AnodeMax;
        for (i = 0; i < n; i++)
            a[i].type = -1;
    }
    d = AnimDataList;
    if (d) {
        n = AnimDataMax;
        for (i = 0; i < n; i++)
            d[i].used = 0;
    }
}

void AtreeAlloc(int anodemax, int animmax)
{
    if (AtreeNodeList == 0) {
        if (anodemax < 0)
            anodemax = 0xE00;
        AnodeMax = anodemax;
        AtreeNodeList = AllocMem(anodemax * sizeof(struct anode));
    }
    if (AnimDataList == 0) {
        if (animmax < 0)
            animmax = 0xC00;
        AnimDataMax = animmax;
        AnimDataList = AllocMem(animmax * sizeof(struct animdata));
    }
    AtreeSetEmpty();
}

void AtreeListLock(int level)
{
    atree_count[level] = NumAtreeList;
    AtreeNodeListLock[level] = AtreeNodeList;
    AtreeDataListLock[level] = AnimDataList;
}

void AtreeInitLists(int level)
{
    int i, n;
    struct anode *a;
    struct animdata *d;
    NumAtreeList = atree_count[level];
    for (i = NumAtreeList; i < 24; i++)
        AtreeListList[i] = 0;
    AtreeNumNodes = 0;
    AtreeNodeFirstFree = 0;
    AtreeNodeList = a = AtreeNodeListLock[level];
    AnimDataNum = 0;
    AnimDataFirstFree = 0;
    AnimDataList = d = AtreeDataListLock[level];
    if (a) {
        n = AnodeMax;
        for (i = 0; i < n; i++)
            a[i].type = -1;
    }
    if (d) {
        n = AnimDataMax;
        for (i = 0; i < n; i++)
            d[i].used = 0;
    }
}

int AtreeFindSeq(struct atree *atree, char *desc)
{
    struct atreeseq *seq = atree->animinfo.seqheader;
    int i;
    for (i = 0; i < atree->animinfo.numseqs; i++)
        if (strcmp(seq[i].name, desc) == 0)
            return i;
    return -1;
}

int AtreeHeaderFindSeq(struct atreeheader *atreehdr, char *desc)
{
    struct atreeseq *seq = ATREEHDR_SEQ(atreehdr);
    int i;
    for (i = 0; i < atreehdr->numseqs; i++)
        if (strcmp(seq[i].name, desc) == 0)
            return i;
    return -1;
}

int AtreeFindNodeIdx(struct anodeinfo *anodeinfo, int nanodes, char *desc, int maxlen)
{
    int i;
    if (desc && *desc) {
        for (i = 0; i < nanodes; i++)
            if (strncmp(anodeinfo[i].mbdesc, desc, maxlen - 1) == 0)
                return i;
        ((void (*)())AudioEndGame)(lbl_00117248, desc);
    }
    return -1;
}

struct mbnode *AtreeFindNode(struct atree *atree, char *desc, int maxlen)
{
    int idx = AtreeFindNodeIdx(atree->anodeinfo, atree->nanodes, desc, maxlen);
    if (idx >= 0)
        return atree->firstanode[idx].node;
    return 0;
}

void InitTexMods(struct atreelist *list, int model)
{
    int i;
    if (list && model >= 0)
        for (i = 0; i < list->ntexmods; i++)
            InitTexMod(&ATREELIST_TEXMODS(list)[i], model);
}

int FindTexMod(struct atreelist *list, char *name, struct texmod **tmod)
{
    int i;
    struct texmod *t;
    if (list) {
        for (i = 0; i < list->ntexmods; i++) {
            t = &ATREELIST_TEXMODS(list)[i];
            if (strncmp(t->name, name, 32) == 0) {
                if (tmod)
                    *tmod = t;
                return t->sourceidx;
            }
        }
    }
    if (tmod)
        *tmod = 0;
    return 0;
}

void DoSeqTexMods(struct mbnode *node, struct atreeseq *seq, int frame)
{
    int i;
    int len;
    struct texmod *t;
    for (i = 0; i < seq->ntexmods; i++) {
        t = &ATREESEQ_TEXMODS(seq)[i];
        len = t->nframes * t->rate;
        if (frame > len && seq->repeat && len > 1)
            frame %= len;
        DoTexModSeqSub(node, t, frame);
    }
}

void DoTexMods(struct atreelist *list)
{
    int i;
    if (list)
        for (i = 0; i < list->ntexmods; i++)
            if (ATREELIST_TEXMODS(list)[i].atree == -1)
                DoTexModSub(&ATREELIST_TEXMODS(list)[i]);
}

int DoAnimation(struct animdata *animdata, struct animinfo *info, float (*mat)[4],
                float *scale, float *initpos);
void DoObjAnimation(struct objanim *oanim, struct mbnode *node, int seq, int frame);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);
int AnimateTree(struct animinfo *info, int nextseq, int frame, float time, int interrupt);

void AnimateNode(struct anode *anode, struct animinfo *info, int update)
{
    int frame;
    int res;
    if (info->seqheader[info->animseq].flags & 1)
        frame = info->numframes - (int)(info->frame + 0.5) - 1;
    else
        frame = (int)(info->frame + 0.5);
    while (anode) {
        switch (anode->type) {
        case 1:
            if (update)
                res = DoAnimation(anode->data.anim, info, anode->node->mat, anode->node->scale,
                                  anode->initpos);
            else
                res = DoAnimation(anode->data.anim, info, 0, 0, 0);
            if (res & 0x700)
                MBTreeSetFlags(anode->node, 8, 0);
            else
                MBTreeClearFlags(anode->node, 8, 0);
            break;
        case 2:
            DoObjAnimation(anode->data.p, anode->node, info->animseq, frame);
            break;
        case 3:
            DoTexModSeqSub(anode->node, anode->data.p, frame);
            break;
        case 4:
            if (info->flags & 4) {
                if (info->animseq == 0)
                    MBTreeSetFlags(anode->node, 0x200000, 1);
                else
                    MBTreeClearFlags(anode->node, 0x200000, 1);
            }
            break;
        }
        if (anode->child)
            AnimateNode(anode->child, info, update);
        anode = anode->next;
    }
}

int DoAnimateTree(struct atree *atree, int nextseq, int frame, float time,
                  int interrupt, int update)
{
    struct anode *root = atree->root;
    struct animinfo *info = &atree->animinfo;
    int didtrans;
    int f;
    if (root == 0 || info == 0)
        return 0;
    didtrans = AnimateTree(info, nextseq, frame, time, interrupt);
    if (didtrans & 8)
        AnimFixPos(root->child, root, info);
    if (update > 0 && info->seqheader) {
        if (info->seqheader[info->animseq].flags & 1)
            f = info->numframes - (int)(info->frame + 0.5) - 1;
        else
            f = (int)(info->frame + 0.5);
        DoSeqTexMods(root->node, &info->seqheader[info->animseq], f);
        AnimateNode(root, info, update);
    }
    return didtrans;
}
int AnimateTreeFrameInterp(struct animinfo *info, int seq, int frame0,
                           int frame1, float frac);

int AnimateATree(struct atree *atree, int nextseq, int interrupt)
{
    return DoAnimateTree(atree, nextseq, 0, 0.0f, interrupt, 1);
}

int AnimateATreeFrame(struct atree *atree, int seq, int frame, int update)
{
    struct anode *root = atree->root;
    int res = AnimateTreeFrameInterp(&atree->animinfo, seq, frame, frame, 0.0f);
    if (update > 0) {
        if (atree->animinfo.seqheader)
            DoSeqTexMods(root->node, &atree->animinfo.seqheader[seq], frame);
        AnimateNode(root, &atree->animinfo, update);
    }
    return res;
}
