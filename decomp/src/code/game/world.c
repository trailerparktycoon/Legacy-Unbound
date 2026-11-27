/* code\game\world.c: world loading and world objects.
 * Covers 0x8C670-0x8C980 (CreateWorldNode to WorldObjGetAllFlags);
 * InitWorldInfo after them is world.1b.c, non-matching. CreateWorldNode and
 * GetWorldPsysIdx are statics with register arguments. NewWorldObject is a
 * static in the original, global here so the asm NewWorld can call it. */
#include <string.h>
#include "shared/gdl_int.h"
#include "shared/world.h"
#include "shared/mb_node.h"

void AudioEndGame(void);
#define printf ((void (*)())AudioEndGame)

struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
void MBTreeSetZMod(struct mbnode *node, int zmod, int subtree);
void MBRemovePsys(struct mbnode *node);
struct mbnode *MBNewWorldPsys(float (*mtx)[4], struct mbnode *parent, struct WORLDPSYS *wpsys,
                              int dynamic, char *name, float *e_dir);
void MBOX_SetObject(struct mbnode *node, char *name);

struct coltri {
    short miny;
    short maxy;
    float scale;
    float norm[3];
    float V1[3];
    short v2x;
    short v2z;
    short v3x;
    short v3z;
};

struct WORLDPSYS {
    unsigned int version;
    short preset;
    char id;
    char dummy;
    char rest[0x130];
};

extern char lbl_0012C0A4[];         /* "World obj with dynamic parent" */
extern char lbl_0012C0C4[];         /* "Unable to find world psys '%c'" */
extern char lbl_0012C0E4[];         /* "PSYS" */
extern char lbl_0012C0EC[];         /* "World psys: bad name: %s" */

static struct mbnode *CreateWorldNode(struct worldobj *wobj, struct worldobj *parent)
{
    struct mbnode *node;
    struct mbnode *pnode;
    int mbflags;

    pnode = CurWorldRoot;
    if (parent)
        pnode = parent->nodeptr;
    node = MBNewNode(pnode, 0, 1);
    node->mat[3][0] = wobj->pos[0];
    node->mat[3][1] = wobj->pos[1];
    node->mat[3][2] = wobj->pos[2];
    if (parent && !(wobj->flags & 0x1001000)) {
        if (parent->flags & 0x1001000)
            printf(lbl_0012C0A4);
        wobj->pos[0] += parent->pos[0];
        wobj->pos[1] += parent->pos[1];
        wobj->pos[2] += parent->pos[2];
    }
    mbflags = (int)(intptr_t)wobj->parent;
    wobj->parent = parent;
    MBTreeSetFlags(node, mbflags, 0);
    if (parent && (parent->flags & 0x2000000))
        wobj->flags |= 0x2000000;
    if ((wobj->flags & 1) && !(wobj->flags & 0x1000))
        MBTreeSetFlags(node, 4, 0);
    if (wobj->flags & 0x8000)
        MBTreeSetFlags(node, 1, 0);
    if (wobj->flags & 0x400)
        MBTreeSetZMod(node, -2, 1);
    return node;
}

static int GetWorldPsysIdx(char id)
{
    int i;

    for (i = 0; i < WorldInfo.nworldpsys; i++) {
        if (WorldInfo.worldpsys[i].id == id)
            return i;
    }
    printf(lbl_0012C0C4, id);
    return -1;
}

int WorldPsysActivate(struct worldobj *wobj)
{
    float tvec[3];
    float *dir;
    char *p;
    int idx;

    if (!(wobj->flags & 0x800000)) {
        p = strstr(wobj->desc, lbl_0012C0E4);
        if (!p) {
            printf(lbl_0012C0EC, wobj);
            return 0;
        }
        idx = GetWorldPsysIdx(p[4]);
        if (idx >= 0) {
            dir = 0;
            if (wobj->nctris > 0) {
                float *norm = WorldInfo.ctris[wobj->ctriidx].norm;
                tvec[0] = norm[0] * -1.0;
                tvec[1] = norm[1] * -1.0;
                tvec[2] = norm[2] * -1.0;
                dir = tvec;
            }
            MBNewWorldPsys(0, wobj->nodeptr, &WorldInfo.worldpsys[idx], wobj->flags & 0x1000,
                           wobj->desc, dir);
            wobj->flags = (wobj->flags & ~0x400000) | 0x800000;
        }
    }
    wobj->nodeptr->flags &= ~2;
    return 1;
}

int WorldPsysDeActivate(struct worldobj *wobj)
{
    if (wobj->flags & 0x800000) {
        MBRemovePsys(wobj->nodeptr);
        wobj->flags = (wobj->flags & ~0x800000) | 0x400000;
    }
    return 1;
}

void NewWorldObject(struct worldobj *root, struct worldobj *wobj, struct worldobj *parent)
{
    for (;;) {
        if (wobj->flags & 0x800) {
            wobj->nodeptr = CreateWorldNode(wobj, parent);
            if (!(wobj->flags & 0x10000000))
                WorldPsysActivate(wobj);
        } else if ((intptr_t)wobj->nodeptr != 1 && !(wobj->flags & 0x80000000)) {
            wobj->nodeptr = CreateWorldNode(wobj, parent);
        } else {
            wobj->nodeptr = CreateWorldNode(wobj, parent);
            MBOX_SetObject(wobj->nodeptr, wobj->desc);
            wobj->flags |= 0x80000000;
        }
        if (wobj->flags & 0x100)
            wobj->flags &= ~0x3A;
        if (wobj->childidx >= 0)
            NewWorldObject(root, &root[wobj->childidx], wobj);
        if (wobj->nextidx < 0)
            break;
        wobj = &root[wobj->nextidx];
    }
}

int WorldObjGetAllFlags(struct worldobj *wobj)
{
    int flags = 0;

    while (wobj) {
        flags |= wobj->flags;
        wobj = wobj->parent;
    }
    return flags;
}

/* InitWorldInfo (0x8C980) follows in world.1b.c. */
