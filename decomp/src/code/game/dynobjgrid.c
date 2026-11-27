/* code\game\dynobjgrid.c: InitDynobjGrid to WorldDynCollide
 * (0x3B880-0x3BF80), with the file's .bss, static as the original's:
 * InitDynobjList and CreateDynobjGrid need it (cl keeps dynobj_list in a
 * register across the stores only when it is a file static), and
 * WorldDynCollide too; statics.txt exports it for the asm. InitDynobjList
 * (Parked, 0x3B6D0) is a draft that cc.py drops; InitDynobjGrid calls the asm. */
#include "shared/gdl_static.h"
#include <string.h>
#include "shared/world.h"
#include "shared/mb_node.h"
#include "game/worldcol.h"

struct DYNOBJ {
    float mat[4][4];          /* 0x00 */
    short wobjidx;            /* 0x40 */
    unsigned short visited;   /* 0x42 */
}; /* 0x44 */

struct GRID_DYN {
    unsigned short entry;     /* 0x00 */
}; /* 0x2 */

struct GRID_DYN_ENTRY {
    short dynobj_idx;         /* 0x00 */
    unsigned short next;      /* 0x02 */
}; /* 0x4 */

void *AllocMem(int amount);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
void FatalErrorC(const char *str, unsigned int color);

extern float dyngrid_width;
extern float dyngrid_invwidth;
extern char lbl_0011C320[];

/* The file's .bss (PDB order). */
GDL_STATIC int num_dyngridz = 0;
GDL_STATIC int dyngridsize = 0;
GDL_STATIC int dyngrid_count = 0;
GDL_STATIC int num_dyngridx = 0;
GDL_STATIC int dyngrid_index = 0;
GDL_STATIC int dynobj_count = 0;
GDL_STATIC struct GRID_DYN *dyngrid = 0;
GDL_STATIC struct GRID_DYN_ENTRY *dyngrid_list = 0;
GDL_STATIC struct DYNOBJ *dynobj_list = 0;
GDL_STATIC int ObjCheckNum = 0;

/* The original has a copy at 0x3B690 too; InitDynobjList gets it inline. */
static int CalcMaxObjSize(struct worldobj *wobj, float gridHeight, float gridWidth)
{
    int x = 2 - (int)(wobj->rad * -2.0 / gridWidth);
    int z = 2 - (int)(wobj->rad * -2.0 / gridHeight);

    return x * z;
}

/* Parked (docs/matching.md). Compiled in a unit of its own with
 * dynobj_list static there, this comes out as the original but for one
 * register: the first copy of the four-times unrolled loop loads
 * gridobjlist into ecx where the original uses eax. With dynobj_list
 * extern (as a unit that doesn't own the .bss must have it) cl reloads it
 * at every store, so the function only matches from this file. */
static int InitDynobjList(void)
{
    unsigned int co = WorldInfo.grid->count_offset;
    int n = co >> 22;
    unsigned int off = co & 0x3FFFFF;
    int i;
    int total = 0;

    for (i = 0; i < n; i++, off += 2) {
        int idx = *(short *)(WorldInfo.gridobjlist + off);
        dynobj_list[i].wobjidx = idx;
        total += CalcMaxObjSize(&WorldInfo.wobjs[idx], dyngrid_width, dyngrid_width);
    }
    return total;
}

void InitDynobjGrid(void)
{
    float inv = 1.0f / dyngrid_width;

    num_dyngridx = (int)((WorldInfo.worldmax[0] - WorldInfo.worldmin[0]) * inv) + 1;
    num_dyngridz = (int)((WorldInfo.worldmax[2] - WorldInfo.worldmin[2]) * inv) + 1;
    dyngridsize = num_dyngridz * num_dyngridx;
    dyngrid = AllocMem(dyngridsize * 2);
    dynobj_count = WorldInfo.grid->count_offset >> 22;
    dynobj_list = AllocMem(dynobj_count * sizeof(struct DYNOBJ));
    dyngrid_count = InitDynobjList() + 1;
    dyngrid_list = AllocMem(dyngrid_count * sizeof(struct GRID_DYN_ENTRY));
    memset(dyngrid_list, 0, dyngrid_count * sizeof(struct GRID_DYN_ENTRY));
    dyngrid_index = 0;
}

void CreateDynobjGrid(void)
{
    int i;
    int minGx, maxGx, minGz, maxGz;
    int x, z;
    struct DYNOBJ *d;
    struct worldobj *w;
    float *pos;
    struct GRID_DYN *g;

    memset(dyngrid_list, 0, (dyngrid_index + 1) * sizeof(struct GRID_DYN_ENTRY));
    memset(dyngrid, 0, dyngridsize * sizeof(struct GRID_DYN));
    dyngrid_index = 0;
    for (i = 0; i < dynobj_count; i++) {
        d = &dynobj_list[i];
        w = &WorldInfo.wobjs[d->wobjidx];
        if (w->flags & 0x1000000)
            GetWorldMat(w->nodeptr, d->mat, 0);
        d->visited = 0;
        if (w->flags & 0x1000000)
            pos = d->mat[3];
        else if (w->flags & 0x1000)
            pos = w->nodeptr->mat[3];
        else
            pos = w->pos;
        minGx = (int)((pos[0] - w->rad - WorldInfo.worldmin[0]) * dyngrid_invwidth);
        maxGx = (int)((pos[0] + w->rad - WorldInfo.worldmin[0]) * dyngrid_invwidth);
        minGz = (int)((pos[2] - w->rad - WorldInfo.worldmin[2]) * dyngrid_invwidth);
        /* The volatile read keeps rad as the first operand, as in the original. */
        maxGz = (int)((*(float volatile *)&w->rad + pos[2] - WorldInfo.worldmin[2]) * dyngrid_invwidth);
        if (minGx < 0)
            minGx = 0;
        else if (minGx > num_dyngridx - 1)
            minGx = num_dyngridx - 1;
        if (maxGx < 0)
            maxGx = 0;
        else if (maxGx > num_dyngridx - 1)
            maxGx = num_dyngridx - 1;
        if (minGz < 0)
            minGz = 0;
        else if (minGz > num_dyngridz - 1)
            minGz = num_dyngridz - 1;
        if (maxGz < 0)
            maxGz = 0;
        else if (maxGz > num_dyngridz - 1)
            maxGz = num_dyngridz - 1;
        for (z = minGz; z <= maxGz; z++) {
            for (x = minGx; x <= maxGx; x++) {
                g = &dyngrid[z * num_dyngridx + x];
                dyngrid_index++;
                dyngrid_list[dyngrid_index].dynobj_idx = i;
                dyngrid_list[dyngrid_index].next = g->entry;
                g->entry = dyngrid_index;
            }
        }
    }
}

static int NextDynGrid(int *gridx, int *gridz, int dstartx, int dendx, int dstartz,
                       int dendz, float dx, float dz, float slope, float rad)
{
    float xedge;
    float zpos;
    float t;
    float r;
    int x = *gridx;
    int z = *gridz;
    int dir;
    int gz;

    if (dx == 0.0) {
        if (dz >= 0.0) {
            z++;
            r = rad;
            dir = 1;
        } else {
            z--;
            r = -rad;
            dir = 0;
        }
        x++;
        xedge = x * dyngrid_width + WorldInfo.worldmin[0];
        zpos = dz;
    } else {
        if (slope >= 0.0) {
            z++;
            r = rad;
            dir = 1;
        } else {
            z--;
            r = -rad;
            dir = 0;
        }
        x++;
        xedge = x * dyngrid_width + WorldInfo.worldmin[0];
        zpos = (xedge - dstartx) * slope;
    }
    if (z >= 0 && z < num_dyngridz) {
        zpos = zpos + (r * 2 + dstartz);
        if (dir) {
            if (zpos > dendz)
                zpos = dendz;
            if (z <= (int)((zpos - WorldInfo.worldmin[2]) * dyngrid_invwidth)) {
                *gridz = z;
                return 1;
            }
        } else {
            if (zpos < dendz)
                zpos = dendz;
            if (z >= (int)((zpos - WorldInfo.worldmin[2]) * dyngrid_invwidth)) {
                *gridz = z;
                return 1;
            }
        }
    }
    if (dendx < xedge)
        return 0;
    if (x >= num_dyngridx)
        return 0;
    if (dx != 0.0 && !(xedge - dstartx < rad * 2)
        && (t = xedge + dyngrid_width - (rad * 2 + dstartx)) > 0.0)
        zpos = t * slope + dstartz;
    else
        zpos = dstartz;
    if (dir ? zpos > dendz : zpos < dendz)
        zpos = dendz;
    gz = (int)((zpos - WorldInfo.worldmin[2]) * dyngrid_invwidth);
    if (gz >= num_dyngridz || gz < 0)
        return 0;
    *gridx = x;
    *gridz = gz;
    if (x < 0)
        FatalErrorC(lbl_0011C320, 0x800000);
    return 1;
}

void WorldDynCollide(float dstartx, float dendx, float dstartz, float dendz, float dx,
                     float dz, float slope, int mask, float rad, int nocol)
{
    int z;
    int x;
    unsigned int e;
    struct GRID_DYN_ENTRY *ge;
    struct DYNOBJ *d;
    struct worldobj *w;
    int nc;

    ObjCheckNum++;
    if (ObjCheckNum > 64000)
        ObjCheckNum = 1;
    x = (int)((dstartx - WorldInfo.worldmin[0]) * dyngrid_invwidth);
    z = (int)((dstartz - WorldInfo.worldmin[2]) * dyngrid_invwidth);
    if (x < 0)
        x = 0;
    else if (x > num_dyngridx - 1)
        x = num_dyngridx - 1;
    if (z < 0)
        z = 0;
    else if (z > num_dyngridz - 1)
        z = num_dyngridz - 1;
    do {
        e = dyngrid[z * num_dyngridx + x].entry;
        while (e) {
            ge = &dyngrid_list[e];
            d = &dynobj_list[ge->dynobj_idx];
            if (d->visited != ObjCheckNum) {
                d->visited = ObjCheckNum;
                w = &WorldInfo.wobjs[d->wobjidx];
                nc = w->nocol;
                if (w->parent)
                    nc |= w->parent->nocol;
                if ((mask & w->flags) && !(nocol & nc) && !(w->flags & 0x10000000)
                    && w->ctriidx >= 0) {
                    WorldObjCollide(w, rad, w->nctris, 0, d->mat);
                    if (ExitCollisionEarly())
                        return;
                }
            }
            e = ge->next;
        }
        if (ExitCollisionEarly())
            return;
    } while (NextDynGrid(&x, &z, (int)dstartx, (int)dendx, (int)dstartz, (int)dendx,
                         dx, dz, slope, rad));
}
