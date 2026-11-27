/* code\game\atree.c, a run: AnimDataFree to AtreeNodeSetParent
 * (0x15930-0x16480), with the file's .bss (0x1334A0-0x13352C) as statics.
 * statics.txt exports the statics atree_5.c and the asm AtreeDelete (Parked)
 * still reach by name. AnimDataFree, AtreeNodeInit and AtreeRemoveNodeSub
 * take register arguments; AtreeRemoveNodeChild is global so that cl emits
 * it (and the two statics it reaches) without AtreeDelete. */
#include "shared/gdl_static.h"
#include <string.h>
#include "game/atree.h"
#include "game/anim.h"
#include "shared/fakelib.h"

struct atreeinfo {
    char name[32];                   /* 0x00 */
    int offset;                      /* 0x20 */
};

struct animheader *SetupAnimHeader(uintptr_t addr, struct animheader *newheader);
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

/* .bss 0x1334A0-0x13352C, in the PDB's order. */
GDL_STATIC struct anode *AtreeNodeList = 0;
GDL_STATIC struct animdata *AnimDataList = 0;
GDL_STATIC int AtreeNumNodes = 0;
GDL_STATIC int AtreeNodeFirstFree = 0;
GDL_STATIC int AnodeMax = 0;
GDL_STATIC int AnimDataNum = 0;
GDL_STATIC int AnimDataFirstFree = 0;
GDL_STATIC int AnimDataMax = 0;
int MaxNumAnodes = 0;
int MaxNumAnimData = 0;
int NumAtreeList = 0;
GDL_STATIC int atree_count[8] = {0};
GDL_STATIC struct anode *AtreeNodeListLock[8] = {0};
GDL_STATIC struct animdata *AtreeDataListLock[8] = {0};/* Communal (PDB 0xC5DF60, 0xC5DFC0 and 0xC5E020, +0x70380). */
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
            anode->offset = (intptr_t)info->animheader + offset;
            anode->data.anim = GetAnimData();
        } else {
            anode->offset = 0;
            anode->data.anim = 0;
        }
        InitAnimData(anode->data.anim, (struct animseqinfo *)anode->offset);
        break;
    case 2:
        anode->offset = offset >= 0 ? (intptr_t)info->oanimheader + offset : 0;
        anode->data.p = (void *)anode->offset;
        break;
    case 3:
        anode->data.p = (void *)(anode->offset = (intptr_t)info->seqheader + offset);
        break;
    case 4:
        anode->offset = (intptr_t)info->seqheader + offset;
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
    info->animheader = ATREEHDR_ANIM(atreeheader);
    info->oanimheader = ATREEHDR_OANIM(atreeheader);
    info->seqheader = ATREEHDR_SEQ(atreeheader);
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
        nodeinfo = &ATREEHDR_NODEINFO(atreeheader)[i];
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
    atree->anodeinfo = ATREEHDR_NODEINFO(atreeheader);
    atree->firstanode = newnodes;
    if (root == 0)
        FatalErrorC(lbl_001171F0, 0x804060);
    return root;
}

struct anode *AtreeInit(struct atreeheader *atreeheader, struct atree *atree,
                        char *prefix, unsigned int flags)
{
    return AtreeInitSub(atreeheader, atree, prefix, flags, 1);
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
#if GDL_PTR32
    if (list->atreeinfo)
        list->atreeinfo = (struct atreeinfo *)((char *)list + (intptr_t)list->atreeinfo);
    if (list->texmods)
        list->texmods = (struct texmod *)((char *)list + (intptr_t)list->texmods);
    if (list->version >= 8 && list->psys)
        list->psys = (struct WORLDPSYS *)((char *)list + (intptr_t)list->psys);
    for (i = 0; i < list->natrees; i++) {
        hdr = (struct atreeheader *)((char *)list + list->atreeinfo[i].offset);
        hdr->seq = (struct atreeseq *)((char *)hdr + (intptr_t)hdr->seq);
        hdr->nodeinfo = (struct anodeinfo *)((char *)hdr + (intptr_t)hdr->nodeinfo);
        if (hdr->animheader)
            hdr->animheader = SetupAnimHeader((uintptr_t)hdr + (intptr_t)hdr->animheader, 0);
        if (hdr->oanimheader)
            hdr->oanimheader = (struct objanimheader *)((char *)hdr + (intptr_t)hdr->oanimheader);
        InitOAnimList(hdr->oanimheader, model);
        n = hdr->numseqs;
        texmods = list->texmods;
        seq = hdr->seq;
        for (j = 0; j < n; j++)
            seq[j].texmods = &texmods[(intptr_t)seq[j].texmods];
        hdr->model = model;
    }
#else
    /* The file's offsets don't fit its pointer fields, so the file keeps
     * them (atree.h's ATREE* accessors add the base where they are read).
     * Only the atreeseqs' texmod indexes change: into each one's offset to
     * its texmod, since a reader has the atreeseq but not the list. The
     * animheader's offsets stay too (SetupAnimHeader would return it as
     * it is). */
    texmods = ATREELIST_TEXMODS(list);
    for (i = 0; i < list->natrees; i++) {
        hdr = (struct atreeheader *)((char *)list + ATREELIST_INFO(list)[i].offset);
        InitOAnimList(ATREEHDR_OANIM(hdr), model);
        n = hdr->numseqs;
        seq = ATREEHDR_SEQ(hdr);
        for (j = 0; j < n; j++)
            seq[j].texmods = texmods ? (uint32_t)((char *)&texmods[seq[j].texmods] - (char *)&seq[j]) : 0;
        hdr->model = model;
    }
#endif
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
    info = ATREELIST_INFO(list);
    for (i = 0; i < list->natrees; i++, info++)
        if (strcmp(desc, info->name) == 0)
            return (struct atreeheader *)((char *)list + ATREELIST_INFO(list)[i].offset);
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
        hdr = (struct atreeheader *)((char *)atreelist + ATREELIST_INFO(atreelist)[0].offset);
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

GDL_STATIC void AtreeRemoveNodeSub(struct anode *anode)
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

void AtreeRemoveNodeChild(struct anode *child)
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
