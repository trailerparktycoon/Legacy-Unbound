/* code\game\atree.c, whole file (0x15930-0x16D40, .bss 0x1334A0-0x13352C).
 * WIP, not a unit: every function matches but AtreeDelete (docs/matching.md,
 * Parked). AtreeRemoveNode is the PDB's static (anode, delchildren, root),
 * inlined with AtreeRemoveNodeChild and AtreeNodePrevNode. With `n = root`
 * set before the parent test cl gets the hoisted `mov ecx, ebx`, but it
 * still drops the original's `test ecx, ecx; je` before the prev->next
 * store, swaps eax and ecx in the search loops and stores atree->root = 0
 * as an immediate (the original stores ebp).
 * AnimDataFree, AtreeNodeInit and AtreeRemoveNodeSub take register
 * arguments, so their callers have to be in this unit too. */
#include <string.h>
#include "game/atree.h"
#include "game/anim.h"
#include "shared/fakelib.h"

struct atreeinfo {
    char name[32];                   /* 0x00 */
    int offset;                      /* 0x20 */
};

struct animheader *SetupAnimHeader(unsigned int addr, struct animheader *newheader);
void InitOAnimList(struct objanimheader *header, int model);
void FatalErrorC(const char *str, unsigned int color);
char *strncpy(char *dst, const char *src, unsigned int n);
char *strncat(char *dst, const char *src, unsigned int n);
void InitAnimInfo(struct animinfo *info, int flags);
void InitAnimData(struct animdata *data, struct animseqinfo *animseq);
void *InitPsysData(struct mbnode *parent, struct WORLDPSYS *wpsys, float *e_dir);
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
struct mbnode *MBNewObject(int mbidx, float (*mat)[4], struct mbnode *parent, unsigned int flags);
struct mbnode *MBOX_NewObject(char *name, float (*mat)[4], struct mbnode *parent,
                              unsigned int flags);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBNodeSetParent(struct mbnode *node, struct mbnode *parent);
struct mbnode *MBRemoveNode(struct mbnode *node, int delchildren);
void *AllocMem(int amount);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);

/* .bss 0x1334A0-0x13352C, in the PDB's order; atree.2.c sees externs
 * (statics.txt exports them from atree.c). */
#ifndef ATREE_NO_BSS
static struct anode *AtreeNodeList = 0;
static struct animdata *AnimDataList = 0;
static int AtreeNumNodes = 0;
static int AtreeNodeFirstFree = 0;
static int AnodeMax = 0;
static int AnimDataNum = 0;
static int AnimDataFirstFree = 0;
static int AnimDataMax = 0;
int MaxNumAnodes = 0;
int MaxNumAnimData = 0;
int NumAtreeList = 0;
static int atree_count[8] = {0};
static struct anode *AtreeNodeListLock[8] = {0};
static struct animdata *AtreeDataListLock[8] = {0};
#else
extern struct anode *AtreeNodeList;
extern struct animdata *AnimDataList;
extern int AtreeNumNodes;
extern int AtreeNodeFirstFree;
extern int AnodeMax;
extern int AnimDataNum;
extern int AnimDataFirstFree;
extern int AnimDataMax;
extern int MaxNumAnodes;
extern int MaxNumAnimData;
extern int NumAtreeList;
extern int atree_count[8];
extern struct anode *AtreeNodeListLock[8];
extern struct animdata *AtreeDataListLock[8];
#endif
/* Communal (PDB 0xC5DF60, 0xC5DFC0 and 0xC5E020, +0x70380). */
extern struct atreelist *AtreeListList[24];
extern int AtreeListModel[24];
extern char lbl_00BEDCA0[24][16];
#define AtreeListPrefix lbl_00BEDCA0
/* Colour FatalErrorC hands pbErrorDie. */
extern unsigned int lbl_0012ED1C;
/* Fatal and warning messages and a node name (.rdata). */
extern char lbl_001170EC[];
extern char lbl_00117104[];
extern char lbl_0011713C[];
extern char lbl_0011715C[];
extern char lbl_00117174[];
extern char lbl_0011718C[];
extern char lbl_001171A4[];
extern char lbl_001171C0[];
extern char lbl_001171C8[];
extern char lbl_001171F0[];
extern char lbl_00117204[];
extern char lbl_00117218[];
extern char lbl_00117234[];
extern char lbl_00117248[];

#pragma auto_inline(off)
static void AnimDataFree(struct animdata *animdata)
{
    int idx;
    animdata->used = 0;
    idx = animdata - AnimDataList;
    if (idx >= 0 && idx < AnimDataFirstFree)
        AnimDataFirstFree = idx;
}

#pragma auto_inline(on)

static struct animdata *GetAnimData(void)
{
    int i;
    struct animdata *d;
    for (i = AnimDataFirstFree; i < AnimDataNum; i++)
        if (AnimDataList[i].used == 0)
            break;
    if (i >= AnimDataNum) {
        if (AnimDataNum >= AnimDataMax) {
            lbl_0012ED1C = 0xFFFF00;
            FatalErrorC(lbl_001170EC, 0x804060);
        }
        AnimDataNum++;
        if (AnimDataNum > MaxNumAnimData)
            MaxNumAnimData = AnimDataNum;
    }
    AnimDataFirstFree = i + 1;
    AnimDataList[i].used = 1;
    return &AnimDataList[i];
}

static void AtreeNodeInit(struct anode *anode, struct anode *parent, char *mbdesc,
                          struct animinfo *info, struct anodeinfo *nodeinfo, int model)
{
    int idx;
    int offset;
    if (!(nodeinfo->flags & 1) && *mbdesc) {
        idx = MBOX_FindObject_Sub(mbdesc, model, model, 1);
        anode->node = MBNewObject(idx, 0, parent ? parent->node : 0, 0);
    } else {
        anode->node = MBOX_NewObject(0, 0, parent ? parent->node : 0, 0);
        if (nodeinfo->type != 2)
            MBTreeSetFlags(anode->node, 1, 0);
    }
    if (anode->node == 0) {
        lbl_0012ED1C = 0xFFFF00;
        FatalErrorC(lbl_00117104, 0x804060);
    }
    MBTreeSetFlags(anode->node, nodeinfo->mbflags, 0);
    anode->type = nodeinfo->type;
    offset = nodeinfo->offset;
    switch (nodeinfo->type) {
    case 1:
        if (offset >= 0) {
            anode->offset = (int)info->animheader + offset;
            anode->data.anim = GetAnimData();
        } else {
            anode->offset = 0;
            anode->data.anim = 0;
        }
        InitAnimData(anode->data.anim, (struct animseqinfo *)anode->offset);
        break;
    case 2:
        anode->offset = offset >= 0 ? (int)info->oanimheader + offset : 0;
        anode->data.p = (void *)anode->offset;
        break;
    case 3:
        anode->data.p = (void *)(anode->offset = (int)info->seqheader + offset);
        break;
    case 4:
        anode->offset = (int)info->seqheader + offset;
        anode->data.p = InitPsysData(anode->node, (struct WORLDPSYS *)anode->offset,
                                     (float *)(nodeinfo->mbdesc + 20));
        break;
    default:
        anode->offset = 0;
        break;
    }
    anode->initpos[0] = nodeinfo->initpos[0];
    anode->initpos[1] = nodeinfo->initpos[1];
    anode->initpos[2] = nodeinfo->initpos[2];
    anode->node->mat[3][0] = anode->initpos[0];
    anode->node->mat[3][1] = anode->initpos[1];
    anode->node->mat[3][2] = anode->initpos[2];
    anode->child = 0;
    anode->next = 0;
    anode->parent = parent;
}

static struct anode *AtreeCreateNodes(int num)
{
    int i, first;
    if (num < 1)
        return 0;
    first = AtreeNodeFirstFree;
    for (i = AtreeNodeFirstFree; i < AtreeNumNodes; i++) {
        if (AtreeNodeList[i].type != -1)
            first = i + 1;
        else if (i - first + 1 >= num)
            break;
    }
    if (first + num > AnodeMax) {
        ((void (*)())AudioEndGame)(lbl_0011713C, i + num);
        return 0;
    }
    if (first + num >= AtreeNumNodes) {
        AtreeNumNodes = first + num;
        if (AtreeNumNodes > MaxNumAnodes)
            MaxNumAnodes = AtreeNumNodes;
    }
    if (first == AtreeNodeFirstFree)
        AtreeNodeFirstFree += num;
    return &AtreeNodeList[first];
}
struct anode *AtreeNodePrevNode(struct anode *anode, struct anode *root)
{
    struct anode *n;
    if (anode->parent == 0) {
        for (n = root; n && n->next; n = n->next)
            if (n->next == anode)
                return n;
        return 0;
    }
    n = anode->parent->child;
    if (n == anode)
        return 0;
    while (n->next != anode)
        n = n->next;
    return n;
}

static __forceinline void AppendSibling(struct anode *first, struct anode *anode)
{
    struct anode *n, *prev;
    prev = first;
    for (n = first->next; n && n != first; n = n->next)
        prev = n;
    prev->next = anode;
}

void AtreeNodeInsert(struct anode *anode, struct anode *parent, struct anode *root)
{
    anode->parent = parent;
    if (parent == 0) {
        if (root)
            AppendSibling(root, anode);
    } else if (parent->child == 0) {
        parent->child = anode;
    } else {
        AppendSibling(parent->child, anode);
    }
}

struct anode *AtreeInitSub(struct atreeheader *atreeheader, struct atree *atree,
                           char *prefix, unsigned int flags, int fatal)
{
    int rootidx;
    int model;
    char namebuf[16];
    struct anode *root;
    struct anode *parent;
    struct anode *newnodes;
    struct anode *anode;
    struct anodeinfo *nodeinfo;
    struct animinfo *info;
    int i;
    model = atreeheader->model;
    rootidx = -1;
    root = 0;
    if (atreeheader->numnodes > 0x200) {
        lbl_0012ED1C = 0xFFFF00;
        FatalErrorC(lbl_0011715C, 0x804060);
    }
    info = &atree->animinfo;
    info->animheader = atreeheader->animheader;
    info->oanimheader = atreeheader->oanimheader;
    info->seqheader = atreeheader->seq;
    info->numseqs = atreeheader->numseqs;
    InitAnimInfo(info, 0);
    newnodes = AtreeCreateNodes(atreeheader->numnodes);
    if (newnodes == 0) {
        if (fatal) {
            lbl_0012ED1C = 0xFFFF00;
            FatalErrorC(lbl_00117174, 0x804060);
        } else {
            return 0;
        }
    }
    for (i = 0; i < atreeheader->numnodes; i++) {
        anode = &newnodes[i];
        nodeinfo = &atreeheader->nodeinfo[i];
        if (nodeinfo->parentidx >= i)
            FatalErrorC(lbl_0011718C, 0x804060);
        if (nodeinfo->parentidx >= 0) {
            if (root == 0)
                FatalErrorC(lbl_001171A4, 0x804060);
            parent = &newnodes[nodeinfo->parentidx];
        } else {
            parent = 0;
        }
        if (nodeinfo->mbdesc[0]) {
            if (prefix) {
                strncpy(namebuf, prefix, 15);
                strncat(namebuf, nodeinfo->mbdesc, 15 - strlen(prefix));
                if (MBOX_FindObject_Sub(namebuf, model, model, -1) >= 0)
                    goto named;
            }
            strncpy(namebuf, atreeheader->prefix, 15);
            strncat(namebuf, nodeinfo->mbdesc, 15 - strlen(atreeheader->prefix));
        named:
            namebuf[15] = 0;
        } else {
            namebuf[0] = 0;
        }
        if (anode) {
            AtreeNodeInit(anode, parent, namebuf, &atree->animinfo, nodeinfo, model);
            AtreeNodeInsert(anode, parent, root);
        }
        if (strcmp(nodeinfo->mbdesc, lbl_001171C0) == 0)
            MBTreeSetFlags(anode->node, 1, 0);
        MBTreeSetFlags(anode->node, flags, 0);
        if (parent == 0) {
            if (root == 0) {
                rootidx = i;
                root = anode;
            } else {
                ((void (*)())AudioEndGame)(lbl_001171C8, namebuf, i, rootidx);
            }
        }
    }
    atree->nanodes = atreeheader->numnodes;
    atree->anodeinfo = atreeheader->nodeinfo;
    atree->firstanode = newnodes;
    if (root == 0)
        FatalErrorC(lbl_001171F0, 0x804060);
    return root;
}

void AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
               char *prefix, unsigned int flags)
{
    AtreeInitSub(atreeheader, atree, prefix, flags, 1);
}
int SetupAtreeList(struct atreelist *list, int model, int index)
{
    int i, j;
    struct atreeheader *hdr;
    struct atreeseq *seq;
    struct texmod *texmods;
    int n;
    if (list->version & 0x8000)
        return list->version & 0x7FFF;
    if (list->atreeinfo)
        list->atreeinfo = (struct atreeinfo *)((char *)list + (int)list->atreeinfo);
    if (list->texmods)
        list->texmods = (struct texmod *)((char *)list + (int)list->texmods);
    if (list->version >= 8 && list->psys)
        list->psys = (struct WORLDPSYS *)((char *)list + (int)list->psys);
    for (i = 0; i < list->natrees; i++) {
        hdr = (struct atreeheader *)((char *)list + list->atreeinfo[i].offset);
        hdr->seq = (struct atreeseq *)((char *)hdr + (int)hdr->seq);
        hdr->nodeinfo = (struct anodeinfo *)((char *)hdr + (int)hdr->nodeinfo);
        if (hdr->animheader)
            hdr->animheader = SetupAnimHeader((unsigned int)hdr + (int)hdr->animheader, 0);
        if (hdr->oanimheader)
            hdr->oanimheader = (struct objanimheader *)((char *)hdr + (int)hdr->oanimheader);
        InitOAnimList(hdr->oanimheader, model);
        n = hdr->numseqs;
        texmods = list->texmods;
        seq = hdr->seq;
        for (j = 0; j < n; j++)
            seq[j].texmods = &texmods[(int)seq[j].texmods];
        hdr->model = model;
    }
    if (index < 0) {
        if (NumAtreeList < 24) {
            index = NumAtreeList++;
        } else {
            lbl_0012ED1C = 0xFFFF80;
            FatalErrorC(lbl_00117204, 0x804060);
        }
    }
    AtreeListList[index] = list;
    AtreeListModel[index] = model;
    AtreeListPrefix[index][0] = 0;
    list->version = index | 0x8000;
    return index;
}

struct atreeheader *AtreeMatch(struct atreelist *list, char *desc, int warn)
{
    int i;
    struct atreeinfo *info;
    if (list == 0)
        FatalErrorC(lbl_00117218, 0x804060);
    info = list->atreeinfo;
    for (i = 0; i < list->natrees; i++, info++)
        if (strcmp(desc, info->name) == 0)
            return (struct atreeheader *)((char *)list + list->atreeinfo[i].offset);
    if (warn)
        ((void (*)())AudioEndGame)(lbl_00117234, desc);
    return 0;
}

struct anode *AtreeListInit(struct atreelist *atreelist, char *desc, struct atree *atree,
                            char *prefix, unsigned int flags)
{
    int i;
    struct atreeheader *hdr;
    for (i = 0; i < NumAtreeList; i++)
        if (AtreeListList[i] == atreelist)
            strncpy(AtreeListPrefix[i], prefix, 16);
    if (desc) {
        hdr = AtreeMatch(atreelist, desc, 1);
        if (!hdr)
            return 0;
        return AtreeInitSub(hdr, atree, prefix, flags, 1);
    } else {
        hdr = (struct atreeheader *)((char *)atreelist + atreelist->atreeinfo[0].offset);
        return AtreeInitSub(hdr, atree, prefix, flags, 1);
    }
}

int AtreeModel(struct atreelist *list)
{
    int i;
    for (i = 0; i < NumAtreeList; i++)
        if (AtreeListList[i] == list)
            return AtreeListModel[i];
    return -1;
}

static void AtreeRemoveNodeSub(struct anode *anode)
{
    int idx;
    struct mbnode *p;
    if (anode->node) {
        switch (anode->type) {
        case 1:
            AnimDataFree(anode->data.anim);
            break;
        case 4:
            p = anode->data.p;
            if (p && p->parent == anode->node && p->type == 0xE)
                MBRemoveNode(p, 0);
            break;
        }
        MBRemoveNode(anode->node, 0);
        anode->node = 0;
    }
    anode->type = -1;
    anode->data.p = 0;
    idx = anode - AtreeNodeList;
    if (idx >= 0 && idx < AtreeNodeFirstFree)
        AtreeNodeFirstFree = idx;
}

static void AtreeRemoveNodeChild(struct anode *child)
{
    while (child) {
        if (child->child)
            AtreeRemoveNodeChild(child->child);
        AtreeRemoveNodeSub(child);
        child = child->next;
    }
}
static void AtreeRemovePsysSub(struct anode *anode)
{
    while (anode) {
        AtreeRemovePsysSub(anode->child);
        if (anode->type == 4 && anode->data.p)
            anode->data.p = MBRemoveNode(anode->data.p, 0);
        anode = anode->next;
    }
}

void AtreeKillPsys(struct atree *atree)
{
    AtreeRemovePsysSub(atree->root);
}

void AtreeNodeSetParent(struct anode *anode, struct anode *newparent,
                        struct anode *root, int setmb)
{
    struct anode *p = anode->parent;
    if (p) {
        if (p == newparent)
            return;
        if (p->child == anode) {
            p->child = anode->next;
            goto unlinked;
        }
    }
    AtreeNodePrevNode(anode, root)->next = anode->next;
unlinked:
    anode->next = 0;
    anode->parent = newparent;
    if (newparent) {
        if (newparent->child == 0)
            newparent->child = anode;
        else
            AppendSibling(newparent->child, anode);
    }
    if (setmb && anode->node)
        MBNodeSetParent(anode->node, newparent->node);
}

static struct anode *AtreeRemoveNode(struct anode *anode, int delchildren, struct anode *root)
{
    struct anode *prev;
    if (delchildren)
        AtreeRemoveNodeChild(anode->child);
    if (anode->parent && anode->parent->child == anode) {
        anode->parent->child = anode->next;
    } else if (anode == root) {
        root = anode->next;
    } else {
        prev = AtreeNodePrevNode(anode, root);
        if (prev)
            prev->next = anode->next;
    }
    AtreeRemoveNodeSub(anode);
    return root;
}

void AtreeDelete(struct atree *atree)
{
    struct anode *anode = atree->root;
    struct anode *root = anode;
    struct anode *next;
    while (anode) {
        next = anode->next;
        root = AtreeRemoveNode(anode, 1, root);
        anode = next;
    }
    atree->root = 0;
}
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
    struct atreeseq *seq = atreehdr->seq;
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
            InitTexMod(&list->texmods[i], model);
}

int FindTexMod(struct atreelist *list, char *name, struct texmod **tmod)
{
    int i;
    struct texmod *t;
    if (list) {
        for (i = 0; i < list->ntexmods; i++) {
            t = &list->texmods[i];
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
        t = &seq->texmods[i];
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
            if (list->texmods[i].atree == -1)
                DoTexModSub(&list->texmods[i]);
}

int DoAnimation(struct animdata *animdata, struct animinfo *info, float (*mat)[4],
                float *scale, float *initpos);
void DoObjAnimation(struct objanim *oanim, struct mbnode *node, int seq, int frame);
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
