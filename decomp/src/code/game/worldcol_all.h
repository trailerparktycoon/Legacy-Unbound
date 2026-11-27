/* The whole of code\game\worldcol.c, the source for worldcol.c,
 * worldcol_2.c and worldcol_3.c: each unit includes it and cc.py keeps only
 * the functions in its range. Putting WorldCollide's callers in the same
 * translation unit gives the register-argument static its original
 * convention. */
#ifndef WORLDCOL_ALL_H
#define WORLDCOL_ALL_H
#define WORLDCOL_STATICS
#include "shared/gdl_static.h"
#include "game/worldcol.h"
#include "shared/mb_node.h"

/* The swept line's bounds, the world's grid origin and the nearest hit,
 * in the PDB's order. Zero initialisers keep them in order in .bss.
 * worldcol.c owns them (WORLDCOL_OWNER); the other units of the file
 * refer to them by name (statics.txt exports them). col_obj is static too:
 * WorldCollide then keeps it in a register across its stores through col. */
#ifdef WORLDCOL_OWNER
GDL_STATIC float startz = 0;
GDL_STATIC float endz = 0;
GDL_STATIC float endx = 0;
GDL_STATIC float worldminx = 0;
GDL_STATIC struct worldobj *col_obj = 0;
GDL_STATIC float worldminz = 0;
GDL_STATIC float col_dist = 0;
GDL_STATIC float col_pos[4] = {0};
GDL_STATIC float startx = 0;
#else
extern float startz;
extern float endz;
extern float endx;
extern float worldminx;
extern struct worldobj *col_obj;
extern float worldminz;
extern float col_dist;
extern float col_pos[4];
extern float startx;
#endif

extern float unitmat[4][4];
extern float downmat[4][4];

float NormalVector(float *v);
float fqdist(float a, float b);
void CopyMat3(float (*a)[4], float (*b)[4]);
void MulBodyVecMat4(float *vin, float *vout, float (*M)[4]);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
int TriLineCol(struct coltri *tri, float *col);
float BTriLineCol(struct coltri *tri, float *col, float rad);

/* The distance from pt to the segment linea-lineb, with the nearest point
 * on it in colpt when colpt is given. */
float PointLineColl(float *pt, float *linea, float *lineb, float *colpt)
{
    float linevec[3];
    float dp;
    float dvec[3];
    float tcolpt[3];
    float len;
    float d0;
    float d;

    linevec[0] = lineb[0] - linea[0];
    linevec[1] = lineb[1] - linea[1];
    linevec[2] = lineb[2] - linea[2];
    len = NormalVector(linevec);
    dvec[0] = pt[0] - linea[0];
    dvec[1] = pt[1] - linea[1];
    dvec[2] = pt[2] - linea[2];
    dp = dvec[2] * linevec[2] + dvec[1] * linevec[1] + dvec[0] * linevec[0];
    if (dp <= 0.0f) {
        d0 = fqdist(dvec[0], dvec[2]);
        d = fqdist(d0, dvec[1]);
        if (colpt) {
            colpt[0] = linea[0];
            colpt[1] = linea[1];
            colpt[2] = linea[2];
        }
        return d;
    }
    if (dp >= len) {
        dvec[0] = pt[0] - lineb[0];
        dvec[1] = pt[1] - lineb[1];
        dvec[2] = pt[2] - lineb[2];
        d0 = fqdist(dvec[0], dvec[2]);
        d = fqdist(d0, dvec[1]);
        if (colpt) {
            colpt[0] = lineb[0];
            colpt[1] = lineb[1];
            colpt[2] = lineb[2];
        }
        return d;
    }
    if (!colpt)
        colpt = tcolpt;
    colpt[0] = dp * linevec[0] + linea[0];
    colpt[1] = dp * linevec[1] + linea[1];
    colpt[2] = dp * linevec[2] + linea[2];
    dvec[0] = pt[0] - colpt[0];
    dvec[1] = pt[1] - colpt[1];
    dvec[2] = pt[2] - colpt[2];
    d0 = fqdist(dvec[0], dvec[2]);
    return fqdist(d0, dvec[1]);
}

/* A rotation taking up to the unit normal n, scaled by s across. */
void CreateMat3Norm(float (*m)[4], float *n, float s)
{
    float n1;
    float n2s;
    float n0;
    float n2;
    float n0s;

    n1 = n[1];
    if (n1 > 0.999) {
        CopyMat3(unitmat, m);
        return;
    }
    if (n1 < -0.999) {
        CopyMat3(downmat, m);
        return;
    }
    n0 = n[0];
    n0s = s * n0;
    n2 = n[2];
    n2s = s * n2;
    m[0][0] = -n2s;
    m[0][1] = 0.0f;
    m[0][2] = n0s;
    m[0][3] = 0.0f;
    m[1][0] = n0;
    m[1][1] = n1;
    m[1][2] = n2;
    m[1][3] = 0.0f;
    m[2][0] = -(n0s * n1);
    m[2][1] = (1.0f - n1 * n1) * s;
    m[2][2] = -(n2s * n1);
    m[2][3] = 0.0f;
}

/* res and mindist sit in a struct: as separate locals cl swaps their frame
 * slots. WorldObjCollide also needs it in the translation unit (without it,
 * cl keeps the dead tvec stores). */
/* Tests the line (or sphere of rad along it) against ntris collision
 * triangles from ctriidx, through trilist when given; returns the nearest
 * hit's distance and fills coltri and colpos with it, -1 for none. */
float CTriListCollide(int ctriidx, int ntris, float rad, struct coltri **coltri,
                      short *trilist, float *colpos, int tcolminy, int tcolmaxy,
                      int ignorenorm)
{
    struct { float res; float mindist; } r;
    int i;
    int idx;
    struct coltri *ct;
    float d;
    float dp;
    float tpos[4];

    r.res = -1.0f;
    r.mindist = 1e21f;
    for (i = 0; i < ntris; i++) {
        if (trilist)
            idx = trilist[i] + ctriidx;
        else
            idx = ctriidx + i;
        if (WorldInfo.coltrichecked[idx] == (char)CheckNum)
            continue;
        WorldInfo.coltrichecked[idx] = (char)CheckNum;
        ct = &WorldInfo.ctris[idx];
        if (!ignorenorm) {
            if (ct->norm[1] < ColMinNormY)
                continue;
            if (ct->norm[1] > ColMaxNormY)
                continue;
            if (ct->maxy < tcolminy)
                continue;
            if (ct->miny > tcolmaxy)
                continue;
        }
        if (CheckFlags & 0x20)
            d = TriLineCol(ct, tpos) ? 0.0 : -1.0;
        else
            d = BTriLineCol(ct, tpos, rad);
        if (d >= 0.0) {
        if (CheckFlags & 0x20) {
            if (coltri)
                *coltri = ct;
            if (colpos) {
                colpos[0] = tpos[0];
                colpos[1] = tpos[1];
                colpos[2] = tpos[2];
            }
            return d;
        }
        if ((CheckFlags & 0x10) && d != 0.0) {
            d *= 10000.0;
        } else {
            float x = tpos[0] - TColFirstP[0];
            float y = tpos[1] - TColFirstP[1];
            float z = tpos[2] - TColFirstP[2];
            d = x * x + y * y + z * z;
        }
        dp = ColDirVec[0] * ct->norm[0] + ColDirVec[1] * ct->norm[1]
           + ColDirVec[2] * ct->norm[2];
        if (dp < 0.0f)
            dp = -dp;
        if (dp < 0.25)
            d *= 0.95;
        if (d < r.mindist) {
            r.mindist = d;
            r.res = d;
            if (coltri)
                *coltri = ct;
            if (colpos) {
                colpos[0] = tpos[0];
                colpos[1] = tpos[1];
                colpos[2] = tpos[2];
            }
        }
        }
    }
    return r.res;
}

/* Tests the line against world object wobj's triangles when its sphere
 * (grown by rad) reaches the line, keeping the nearest hit. */
void WorldObjCollide(struct worldobj *wobj, float rad, int ntris, short *trilist,
                     float (*tmat)[4])
{
    float radius;
    float mat[4][4];
    float dp;
    float tvec[4];
    struct coltri *coltri;
    float *pos;
    float miny;
    float maxy;
    float res;

    if (wobj->flags & 0x1000000) {
        if (!tmat) {
            GetWorldMat(wobj->nodeptr, mat, 0);
            tmat = mat;
        }
        pos = tmat[3];
    } else if (wobj->flags & 0x1000) {
        pos = wobj->nodeptr->mat[3];
    } else {
        pos = wobj->pos;
    }
    tvec[0] = pos[0] - ColFirstP[0];
    tvec[1] = pos[1] - ColFirstP[1];
    tvec[2] = pos[2] - ColFirstP[2];
    dp = ColDirVec[0] * tvec[0] + ColDirVec[1] * tvec[1] + ColDirVec[2] * tvec[2];
    radius = rad + wobj->rad;
    if (ColVecLen + radius < dp)
        return;
    if (-radius > dp)
        return;
    tvec[0] = ColDirVec[0] * dp + ColFirstP[0];
    tvec[1] = ColDirVec[1] * dp + ColFirstP[1];
    tvec[2] = ColDirVec[2] * dp + ColFirstP[2];
    tvec[0] = pos[0] - tvec[0];
    tvec[1] = pos[1] - tvec[1];
    tvec[2] = pos[2] - tvec[2];
    if (!(tvec[0] * tvec[0] + tvec[1] * tvec[1] + tvec[2] * tvec[2] < radius * radius))
        return;
    if (wobj->flags & 0x1000000) {
        MulBodyVecMat4(ColFirstP, TColFirstP, tmat);
        MulBodyVecMat4(ColLastP, TColLastP, tmat);
        miny = (ColMinY - tmat[3][1]) * tmat[1][1];
        maxy = (ColMaxY - tmat[3][1]) * tmat[1][1];
    } else if (wobj->flags & 0x1000) {
        tmat = wobj->nodeptr->mat;
        if (!(wobj->flags & 1)) {
            MulBodyVecMat4(ColFirstP, TColFirstP, tmat);
            MulBodyVecMat4(ColLastP, TColLastP, tmat);
            miny = (ColMinY - tmat[3][1]) * tmat[1][1];
            maxy = (ColMaxY - tmat[3][1]) * tmat[1][1];
        } else {
            TColFirstP[0] = ColFirstP[0] - tmat[3][0];
            TColFirstP[1] = ColFirstP[1] - tmat[3][1];
            TColFirstP[2] = ColFirstP[2] - tmat[3][2];
            TColLastP[0] = ColLastP[0] - tmat[3][0];
            TColLastP[1] = ColLastP[1] - tmat[3][1];
            TColLastP[2] = ColLastP[2] - tmat[3][2];
            miny = ColMinY - tmat[3][1];
            maxy = ColMaxY - tmat[3][1];
        }
    } else {
        TColFirstP[0] = ColFirstP[0];
        TColFirstP[1] = ColFirstP[1];
        TColFirstP[2] = ColFirstP[2];
        TColLastP[0] = ColLastP[0];
        TColLastP[1] = ColLastP[1];
        TColLastP[2] = ColLastP[2];
        miny = ColMinY;
        maxy = ColMaxY;
    }
    res = CTriListCollide(wobj->ctriidx, ntris, rad, &coltri, trilist, tvec,
                          (int)(miny * 64.0), (int)(maxy * 64.0), wobj->flags & 0x40);
    if (!(res >= 0.0))
        return;
    if (wobj->flags & 0x200) {
        if (res < obj_col_dist) {
            obj_col_dist = res;
            obj_col_obj = wobj;
            obj_col_pos[0] = tvec[0];
            obj_col_pos[1] = tvec[1];
            obj_col_pos[2] = tvec[2];
        }
        return;
    }
    if (res < col_dist) {
        col_dist = res;
        col_tri = coltri;
        col_tri_idx = coltri - WorldInfo.ctris;
        col_obj = wobj;
        col_pos[0] = tvec[0];
        col_pos[1] = tvec[1];
        col_pos[2] = tvec[2];
    }
}

extern char lbl_0012C1E8[];         /* negative grid x message */

void FatalErrorC(const char *str, unsigned int color);

/* Steps the grid cell (gridx, gridz) on along the swept line: on in z while
 * the line, widened by rad, stays in this column, else to the next column.
 * A file static in the original (kept global: it matches as one). */
int NextGrid(int *gridx, int *gridz, float dx, float dz, float slope, float rad)
{
    float xedge;
    float zedge;
    float t;
    float r;
    int x;
    int z;
    int up;

    x = *gridx;
    z = *gridz;
    if (dx == 0.0) {
        if (dz >= 0.0) {
            z++;
            r = rad;
            up = 1;
        } else {
            z--;
            r = -rad;
            up = 0;
        }
        x++;
        xedge = x * WorldInfo.gridsize + worldminx;
        t = dz;
    } else {
        if (slope >= 0.0) {
            z++;
            r = rad;
            up = 1;
        } else {
            z--;
            r = -rad;
            up = 0;
        }
        x++;
        xedge = x * WorldInfo.gridsize + worldminx;
        t = (xedge - startx) * slope;
    }
    if (z >= 0 && z < WorldInfo.gridnumz) {
        zedge = t + (r + r + startz);
        if (up) {
            if (zedge > endz)
                zedge = endz;
            if (z <= (int)((zedge - worldminz) * WorldInfo.invgridsize)) {
                *gridz = z;
                return 1;
            }
        } else {
            if (zedge < endz)
                zedge = endz;
            if (z >= (int)((zedge - worldminz) * WorldInfo.invgridsize)) {
                *gridz = z;
                return 1;
            }
        }
    }
    if (!(xedge > endx) && x < WorldInfo.gridnumx) {
        if (dx != 0.0 && !(xedge - startx < rad + rad)) {
            float v = (WorldInfo.gridsize + xedge) - (rad + rad + startx);
            if (v > 0.0)
                zedge = v * slope + startz;
            else
                zedge = startz;
        } else {
            zedge = startz;
        }
        if (up ? zedge > endz : zedge < endz)
            zedge = endz;
        z = (int)((zedge - worldminz) * WorldInfo.invgridsize);
        if (z < WorldInfo.gridnumz && z >= 0) {
            *gridx = x;
            *gridz = z;
            if (x < 0)
                FatalErrorC(lbl_0012C1E8, 0x800000);
            return 1;
        }
    }
    return 0;
}

/* With CheckFlags bit 0x20 set, a search stops once a hit at distance 0
 * is found. */
int ExitCollisionEarly(void)
{
    if ((CheckFlags & 0x20) && col_dist == 0.0)
        return 1;
    return 0;
}

/* WorldCollide (0x8E350, parked: docs/matching.md) is a static with
 * register arguments; its draft here gives the callers after it (worldcol_3.c)
 * its convention, and the asm copy is the one linked. Compiled with the
 * statics defined (as in worldcol.c) it is 12 bytes short: cl keeps endz on
 * the FP stack after the start/end branch (the original only endx), and
 * holds col in ebp for the whole function where the original has 0 there. */
float NormalVector(float *v);
void GetWorldMat(struct mbnode *node, float (*mat)[4], float *offset);
void WorldVector(float *bodvec, float *uvec, float (*uvs)[4]);
void MulVec4Mat4(float *vin, float *vout, float (*M)[4]);
void WorldDynCollide(float dstartx, float dendx, float dstartz, float dendz,
                     float dx, float dz, float slope, int mask, float rad,
                     int nocol);

#define ABS(x) ((x) < 0.0 ? -(x) : (x))

/* Tests the swept sphere pstartp-pendp of radius rad against every world
 * object in mask whose nocol bits miss nocol, walking the grid cells the
 * line crosses, then the dynamic objects. The nearest hit's object is
 * returned, and in col its contact frame (CheckFlags 4: the orientation,
 * 2: the position) and distance. */
static struct worldobj *WorldCollide(float *pstartp, float *pendp,
                                     struct worldcol *col, int mask, float rad,
                                     int nocol)
{
    float dx;
    int z;
    float dz;
    int i;
    float slope;
    int x;
    float tdir[4];
    float tmat[4][4];
    int out;

    out = 0;
    ColFirstP[0] = pstartp[0];
    ColFirstP[1] = pstartp[1];
    ColFirstP[2] = pstartp[2];
    ColLastP[0] = pendp[0];
    ColLastP[1] = pendp[1];
    ColLastP[2] = pendp[2];
    ColDirVec[0] = pendp[0] - pstartp[0];
    ColDirVec[1] = pendp[1] - pstartp[1];
    ColDirVec[2] = pendp[2] - pstartp[2];
    ColVecLen = NormalVector(ColDirVec);
    if (pstartp[0] <= pendp[0]) {
        startx = pstartp[0];
        startz = pstartp[2];
        endz = pendp[2];
        endx = pendp[0];
    } else {
        endz = pstartp[2];
        startx = pendp[0];
        startz = pendp[2];
        endx = pstartp[0];
    }
    if (pstartp[1] < pendp[1]) {
        ColMinY = pstartp[1] - rad;
        ColMaxY = rad + pendp[1];
    } else {
        ColMinY = pendp[1] - rad;
        ColMaxY = rad + pstartp[1];
    }
    dx = endx - startx;
    dz = endz - startz;
    if (dx != 0.0f)
        slope = dz / dx;
    else
        slope = 0.0f;
    startx -= rad;
    endx += rad;
    if (dz >= 0.0f) {
        startz -= rad;
        endz += rad;
    } else {
        startz += rad;
        endz -= rad;
    }
    worldminx = WorldInfo.worldmin[0];
    worldminz = WorldInfo.worldmin[2];
    if (endx < worldminx)
        out = 1;
    if (startx < worldminx) {
        if (dx != 0.0f)
            startz += ABS((worldminx - startx) / dx) * dz;
        startx = worldminx;
    }
    if (endz < worldminz) {
        if (dz == 0.0f) {
            out = 1;
        } else {
            endx -= ABS((worldminz - endz) / dz) * dx;
            endz = worldminz + 0.01;
        }
    }
    if (startz < worldminz) {
        if (dz != 0.0f)
            startx += ABS((worldminz - startz) / dz) * dx;
        startz = worldminz;
    }
    if (++WorldInfo.checknum > 255)
        WorldInfo.checknum = 1;
    CheckNum = WorldInfo.checknum;
    col_obj = 0;
    col_dist = 1e21f;
    obj_col_obj = 0;
    obj_col_dist = 1e21f;
    if (!out) {
        x = (int)((startx - worldminx) * WorldInfo.invgridsize);
        z = (int)((startz - worldminz) * WorldInfo.invgridsize);
        if (x < 0)
            x = 0;
        else if (x > WorldInfo.gridnumx - 1)
            x = WorldInfo.gridnumx - 1;
        if (z < 0)
            z = 0;
        else if (z > WorldInfo.gridnumz - 1)
            z = WorldInfo.gridnumz - 1;
        do {
            struct GRIDROW *row = &WorldInfo.gridrow[z];
            if (x >= row->first && x <= row->last) {
                unsigned int co =
                    WorldInfo.grid[row->offset - row->first + x].count_offset;
                unsigned int off = co & 0x3FFFFF;
                int n = co >> 22;
                for (i = 0; i < n; i++) {
                    short *p = (short *)(WorldInfo.gridobjlist + off);
                    short cnt = p[1];
                    if (cnt) {
                        struct worldobj *wobj = &WorldInfo.wobjs[p[0]];
                        int nc = wobj->nocol;
                        if (wobj->parent)
                            nc |= wobj->parent->nocol;
                        if ((wobj->flags & mask) && !(nocol & nc)
                            && wobj->ctriidx >= 0)
                            WorldObjCollide(wobj, rad, cnt, p + 2, 0);
                        if (ExitCollisionEarly())
                            break;
                        off += cnt * 2 + 4;
                    }
                }
            }
        } while (!ExitCollisionEarly()
                 && NextGrid(&x, &z, dx, dz, slope, rad));
    }
    if (!ExitCollisionEarly())
        WorldDynCollide(startx, endx, startz, endz, dx, dz, slope, mask, rad,
                        nocol);
    if (col && col_obj) {
        if ((col_obj->flags & 0x1000000) && (CheckFlags & 6))
            GetWorldMat(col_obj->nodeptr, tmat, 0);
        if (CheckFlags & 4) {
            if (col_obj->flags & 0x1000000) {
                WorldVector(col_tri->norm, tdir, tmat);
                CreateMat3Norm(col->mat, tdir, col_tri->scale);
                NormalVector(col->mat[0]);
                NormalVector(col->mat[2]);
            } else if (col_obj->flags & 0x1000) {
                if (!(col_obj->flags & 1)) {
                    WorldVector(col_tri->norm, tdir, col_obj->nodeptr->mat);
                    CreateMat3Norm(col->mat, tdir, col_tri->scale);
                    NormalVector(col->mat[0]);
                    NormalVector(col->mat[2]);
                } else {
                    CreateMat3Norm(col->mat, col_tri->norm, col_tri->scale);
                }
            } else {
                CreateMat3Norm(col->mat, col_tri->norm, col_tri->scale);
            }
        }
        if (CheckFlags & 2) {
            if (col_obj->flags & 0x1000000) {
                MulVec4Mat4(col_pos, col->mat[3], tmat);
            } else if (col_obj->flags & 0x1000) {
                if (!(col_obj->flags & 1)) {
                    MulVec4Mat4(col_pos, col->mat[3], col_obj->nodeptr->mat);
                } else {
                    col->mat[3][0] = col_pos[0] + col_obj->nodeptr->mat[3][0];
                    col->mat[3][1] = col_pos[1] + col_obj->nodeptr->mat[3][1];
                    col->mat[3][2] = col_pos[2] + col_obj->nodeptr->mat[3][2];
                    col->mat[3][3] = 1.0f;
                }
            } else {
                col->mat[3][0] = col_pos[0];
                col->mat[3][1] = col_pos[1];
                col->mat[3][2] = col_pos[2];
                col->mat[3][3] = 1.0f;
            }
        }
        col->wobj = col_obj;
        col->sqdist = col_dist;
    }
    return col_obj;
}

/* The floor under pos: the line from topdy above it to botdy below, in
 * floorcol (floor_col when NULL); line also stops at the first hit. */
struct worldobj *FloorCollide(float *pos, struct worldcol *floorcol, float rad,
                              float topdy, float botdy, int line, int nocol)
{
    float ltop[4];
    float lbot[4];

    if (!floorcol)
        floorcol = &floor_col;
    floorcol->wobj = 0;
    ltop[0] = pos[0];
    ltop[1] = pos[1];
    ltop[2] = pos[2];
    lbot[0] = pos[0];
    lbot[1] = pos[1];
    lbot[2] = pos[2];
    ltop[1] += topdy;
    lbot[1] += botdy;
    CheckFlags = 7;
    if (line)
        CheckFlags = 0x17;
    ColMinNormY = 0.5f;
    ColMaxNormY = 2.0f;
    return WorldCollide(ltop, lbot, floorcol, 0x23C, rad, nocol);
}

/* The floor height under pos, or defy when there is none. */
float FloorPos(float *pos, float defy, float rad, int nocol)
{
    if (FloorCollide(pos, 0, rad, 4.0f, -10.0f, 1, nocol))
        return floor_col.mat[3][1];
    return defy;
}

/* Whether the line startp-endp hits a wall, stopping at the first hit;
 * the hit point goes in collp when it is given. */
int FastWallCollide(float *startp, float *endp, float *collp, int nocol)
{
    struct worldobj *obj;

    CheckFlags = 0x20;
    if (collp)
        CheckFlags = 0x22;
    ColMinNormY = -0.866f;
    ColMaxNormY = 0.866f;
    obj = WorldCollide(startp, endp, &wall_col, 0x13A, 0.1f, nocol);
    if (collp) {
        if (obj) {
            collp[0] = wall_col.mat[3][0];
            collp[1] = wall_col.mat[3][1];
            collp[2] = wall_col.mat[3][2];
        } else {
            collp[0] = 0.0f;
            collp[1] = 0.0f;
            collp[2] = 0.0f;
        }
    }
    return obj != 0;
}

/* The wall a player of radius rad hits moving startp-endp. */
struct worldobj *PlayerWallCollide(float *startp, float *endp, float *collp,
                                   float rad)
{
    struct worldobj *obj;

    CheckFlags = 7;
    ColMinNormY = -0.866f;
    ColMaxNormY = 0.866f;
    obj = WorldCollide(startp, endp, &wall_col, 0x13A, rad, 1);
    if (collp) {
        if (obj) {
            collp[0] = wall_col.mat[3][0];
            collp[1] = wall_col.mat[3][1];
            collp[2] = wall_col.mat[3][2];
        } else {
            collp[0] = 0.0f;
            collp[1] = 0.0f;
            collp[2] = 0.0f;
        }
    }
    return obj;
}

/* The wall an enemy of radius rad hits moving startp-endp. */
struct worldobj *EnemyWallCollide(float *startp, float *endp, float *collp,
                                  float rad)
{
    struct worldobj *obj;

    CheckFlags = 7;
    ColMinNormY = -0.866f;
    ColMaxNormY = 0.866f;
    obj = WorldCollide(startp, endp, &wall_col, 0x13A, rad, 2);
    if (collp) {
        if (obj) {
            collp[0] = wall_col.mat[3][0];
            collp[1] = wall_col.mat[3][1];
            collp[2] = wall_col.mat[3][2];
        } else {
            collp[0] = 0.0f;
            collp[1] = 0.0f;
            collp[2] = 0.0f;
        }
    }
    return obj;
}

/* Slides the move dpos from ppos along the wall hit at colp with normal
 * wallnorm: takes off the part that goes into the wall on each axis.
 * Returns 0 when clear of the wall, -1 when an axis had to stop. */
int SlideAlongWall(float *ppos, float *dpos, float *colp, float *wallnorm,
                   float rad)
{
    float d;
    float dx;
    float dz;
    int zmajor;
    int ret;

    d = (ppos[2] + dpos[2] - colp[2]) * wallnorm[2]
        + (ppos[0] + dpos[0] - colp[0]) * wallnorm[0] - rad;
    zmajor = ABS(dpos[0]) < ABS(dpos[2]);
    if (d < 0.0f) {
        ret = 1;
        dx = d * wallnorm[0];
        if (zmajor || (dpos[0] > 0.0f && dx > 0.0f)
            || (dpos[0] < 0.0f && dx < 0.0f)) {
            if (ABS(dx) < ABS(dpos[0]) + rad * 0.5) {
                dpos[0] -= dx;
            } else {
                dpos[0] = 0.0f;
                ret = -1;
            }
        }
        dz = d * wallnorm[2];
        if (!zmajor || (dpos[2] > 0.0f && dz > 0.0f)
            || (dpos[2] < 0.0f && dz < 0.0f)) {
            if (ABS(dz) < ABS(dpos[2]) + rad * 0.5) {
                dpos[2] -= dz;
            } else {
                dpos[2] = 0.0f;
                ret = -1;
            }
        }
    } else {
        ret = 0;
    }
    return ret;
}

/* The wall a weapon of radius rad hits moving startp-endp. */
struct worldobj *WeaponWallCollide(float *startp, float *endp, float *collp,
                                   float rad)
{
    struct worldobj *obj;

    CheckFlags = 7;
    ColMinNormY = -2.0f;
    ColMaxNormY = 2.0f;
    obj = WorldCollide(startp, endp, &wall_col, 0x23E, rad, 4);
    if (collp) {
        if (obj) {
            collp[0] = wall_col.mat[3][0];
            collp[1] = wall_col.mat[3][1];
            collp[2] = wall_col.mat[3][2];
        } else {
            collp[0] = 0.0f;
            collp[1] = 0.0f;
            collp[2] = 0.0f;
        }
    }
    return obj;
}

/* Whether the camera's line startp-endp hits the world. */
int CameraCollide(float *startp, float *endp)
{
    CheckFlags = 3;
    ColMinNormY = -2.0f;
    ColMaxNormY = 2.0f;
    return WorldCollide(startp, endp, &cam_col, 0x3E, 0.1f, 0) != 0;
}

#endif /* WORLDCOL_ALL_H */
