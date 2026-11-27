/* code\game\world.c, DoWorldAnimSub (0x8D4F0-0x8D8D0), after
 * FindWorldAnimNode (world_3.c). Not matching (config/xbox/nonmatching.txt):
 * two scheduling differences remain, which look like the compiler version:
 * the original loads the node's flags before the first scale load (ours
 * after it, wherever the C reads them), and it computes `last` as
 * lea ebp, [eax - 1] where ours does movsx ebp; dec ebp (2 bytes shorter).
 * `state` is a signed short: unsigned, the 0x200/0x100 tests became
 * test bh and the MBTreeClearFlags tails stopped merging. */
#include <math.h>
#include "shared/world.h"
#include "shared/mb_node.h"
#include "game/anim.h"

void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
void CopyMat4(float (*src)[4], float (*dst)[4]);
void ZeroAnimData(struct animdata *data);
int CalcAnimData(struct animdata *data, struct tanimdata *tdata, struct anim *anim,
                 int type, int count, float frame, int numframes);
void CreatePYRMatrix(float (*mat)[4], const float *pyr);
void CreateRYPMatrix(float (*mat)[4], const float *pyr);
void WorldObjectExplode(struct worldobj *wobj, float *pos);
void MBTreeClearFlags(struct mbnode *node, int flags, int subtree);

extern int lbl_00BD4C40;            /* StopTime */
extern float SPF;
extern float unitmat[4][4];

int DoWorldAnimSub(struct worldanim *wanim, struct animdata *animdata, char *blocks)
{
    union {
        struct tanimdata tdata;
        float tmat[4][4];
    } u;
    struct worldobj *wobj;
    struct animseqinfo *seq;
    struct mbnode *node;
    struct anim *anim;
    int type;
    int size;
    short state;
    int last;
    short frame;
    unsigned int nflags;

    wobj = &WorldInfo.wobjs[wanim->wobjidx];
    seq = animdata->seq;
    if (!seq)
        return 0;
    node = wobj->nodeptr;
    if (!node)
        return 0;
    if ((wobj->flags & 0x100000) && (wobj->flags & 0x200000))
        wanim->state &= ~1;
    else if (wobj->flags & 0x100000)
        wanim->state = ((unsigned short)wanim->state & ~0x300) | 3;
    else if (wobj->flags & 0x200000)
        wanim->state = ((unsigned short)wanim->state & ~0x302) | 1;
    else
        wanim->state = ((unsigned short)wanim->state & ~2) | 0x101;
    if (!(wanim->state & 1)) {
        wobj->flags &= ~0x8000000;
        return 0;
    }
    anim = (struct anim *)(blocks + seq->animidx);
    type = seq->type;
    size = seq->size;
    if (!(type & 0xFFF)) {
        CopyMat4(unitmat, node->mat);
        ZeroAnimData(animdata);
    } else if (CalcAnimData(animdata, &u.tdata, anim, type, size, wanim->frame, wanim->nframes)) {
        if (type & 7) {
            if (type & 0x8000)
                CreatePYRMatrix(node->mat, u.tdata.tpyr);
            else
                CreateRYPMatrix(node->mat, u.tdata.tpyr);
        }
        if (type & 0x70) {
            node->mat[3][0] = u.tdata.tpos[0] + wobj->pos[0];
            node->mat[3][1] = u.tdata.tpos[1] + wobj->pos[1];
            node->mat[3][2] = u.tdata.tpos[2] + wobj->pos[2];
        }
        if (type & 0x700) {
            nflags = node->flags;
            node->scale[0] = u.tdata.tscale[0];
            node->scale[1] = u.tdata.tscale[1];
            node->flags = nflags | 8;
            node->scale[2] = u.tdata.tscale[2];
        }
    }
    if ((lbl_00BD4C40 && (wanim->state & 0x100)) || SPF <= 0.0)
        return type;
    wobj->flags = (wobj->flags & 0xFF3FFFFF) | 0x8000000;
    state = wanim->state;
    if (state & 2) {
        wanim->frame -= SPF * 30.0;
        if (wanim->frame < 0.0) {
            if (state & 0x200) {
                wanim->frame = 0;
                wanim->state = state ^ 2;
            } else if (state & 0x100) {
                wanim->frame = wanim->nframes - 1;
                if ((wobj->flags & 0x100F0000) == 0x50000) {
                    GetWorldMat(wobj->nodeptr, u.tmat, 0);
                    WorldObjectExplode(wobj, u.tmat[3]);
                }
            } else {
                wanim->frame = 0;
                wobj->flags &= ~0x8000000;
            }
            wobj->flags |= 0x400000;
            return type;
        }
        frame = wanim->frame;
        if (frame >= wanim->nframes - 2 && (wobj->flags & 0x10000000)) {
            wobj->flags &= ~0x10000000;
            MBTreeClearFlags(wobj->nodeptr, 2, 0);
        }
    } else {
        last = wanim->nframes - 1;
        wanim->frame += SPF * 30.0;
        frame = wanim->frame;
        if (frame >= last) {
            if (state & 0x200) {
                wanim->frame = last;
                wanim->state = state ^ 2;
            } else if (state & 0x100) {
                wanim->frame = 0;
                if ((wobj->flags & 0x100F0000) == 0x50000) {
                    GetWorldMat(wobj->nodeptr, u.tmat, 0);
                    WorldObjectExplode(wobj, u.tmat[3]);
                }
            } else {
                wanim->frame = last;
                wobj->flags &= ~0x8000000;
            }
            wobj->flags |= 0x800000;
            return type;
        }
        if (frame <= 1 && (wobj->flags & 0x10000000)) {
            wobj->flags &= ~0x10000000;
            MBTreeClearFlags(wobj->nodeptr, 2, 0);
        }
    }
    return type;
}
