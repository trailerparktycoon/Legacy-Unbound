/* code\game\btricol.c, the whole-object source the btricol units include
 * (cc.py drops the functions outside each unit's range).
 * btricol.c: WorldVectorNorm and BodyVectorNorm (0x21AD0-0x21C80; the nop at
 * 0x21C71 the mapper calls _BTriLineColASM is padding).
 * btricol.2.c: TriLineCol (0x22390-0x22670).
 * btricol.3b.c: LineLineDist3D2D (0x21980-0x21AD0).
 * btricol.3.c: PointLineDist to LineLineDist (0x213E0-0x21980) and
 * btricol.4.c: BTriLineCol (0x21C80-0x22390), both non-matching: cl
 * substitutes the single-use difference temporaries where the original
 * keeps them all on the FPU stack (in LineLineDist it also keeps the dvec
 * results on the FPU and copies the shared return into each branch), and
 * BTriLineCol has the original's code at its size but other frame slots
 * (the slot tmp and v3 share sits above tpB, not at the bottom) and
 * merges the third edge's tail into the off-plane copy, not the other way.
 * The helpers are statics with register arguments (the PDB has them
 * enregistered); cl gives them those registers from their bodies alone,
 * and statics.txt exports them for the units that call them. */
#include "shared/gdl_static.h"
#include <math.h>
#include "game/worldcol.h"
#include "mb/ml_fmath.h"

GDL_STATIC float PointLineDist(float *pt, float *Lpt, float *Ldir, float Llen, float *col)
{
    float dist;
    float tvec[4];
    float d0, d1, d2;
    float llsq;

    if (col == 0)
        col = tvec;
    d0 = pt[0] - Lpt[0];
    d1 = pt[1] - Lpt[1];
    d2 = pt[2] - Lpt[2];
    dist = d0 * Ldir[0] + d1 * Ldir[1] + d2 * Ldir[2];
    llsq = d0 * d0 + d1 * d1 + d2 * d2;
    if (dist < 0) {
        col[0] = Lpt[0];
        col[1] = Lpt[1];
        col[2] = Lpt[2];
    } else if (dist >= Llen) {
        col[0] = Lpt[0] + Llen * Ldir[0];
        col[1] = Lpt[1] + Llen * Ldir[1];
        col[2] = Lpt[2] + Llen * Ldir[2];
    } else {
        col[0] = Lpt[0] + dist * Ldir[0];
        col[1] = Lpt[1] + dist * Ldir[1];
        col[2] = Lpt[2] + dist * Ldir[2];
    }
    d0 = col[0] - pt[0];
    d1 = col[1] - pt[1];
    d2 = col[2] - pt[2];
    return d0 * d0 + d1 * d1 + d2 * d2;
}

GDL_STATIC float PointLineDist2D(float *pt, float *lA, float *dA, float *col)
{
    float dirA[4];
    float dist;
    float llen;
    float f;
    float dx, dz;
    float llsq;

    llen = sqrt(dA[0] * dA[0] + dA[2] * dA[2]);
    if (llen == 0.0) {
        dx = lA[0] - pt[0];
        dz = lA[2] - pt[2];
        col[0] = lA[0];
        col[1] = lA[1];
        col[2] = lA[2];
        return dx * dx + dz * dz;
    }
    f = 1.0 / llen;
    dx = pt[0] - lA[0];
    dz = pt[2] - lA[2];
    dirA[0] = f * dA[0];
    dirA[1] = f * dA[1];
    dirA[2] = f * dA[2];
    dist = dx * dirA[0] + dz * dirA[2];
    llsq = dx * dx + dz * dz;
    if (dist < 0) {
        col[0] = lA[0];
        col[1] = lA[1];
        col[2] = lA[2];
    } else if (dist >= llen) {
        col[0] = lA[0] + dA[0];
        col[1] = lA[1] + dA[1];
        col[2] = lA[2] + dA[2];
    } else {
        col[0] = lA[0] + dist * dirA[0];
        col[1] = lA[1] + dist * dirA[1];
        col[2] = lA[2] + dist * dirA[2];
    }
    dx = pt[0] - col[0];
    dz = pt[2] - col[2];
    return dx * dx + dz * dz;
}

/* LineLineDist (0x215E0, non-matching): the squared distance between two
 * segments, each a point, a unit direction and a length. L1isect gets the
 * nearest point on the first. */
GDL_STATIC float LineLineDist(float *L1pt, float *L1dir, float L1len, float *L1isect,
                              float *L2pt, float *L2dir, float L2len)
{
    float v_cross[4];
    float near1[4];
    float near2[4];
    float dvec[4];
    float scale_line1, scale_line2;
    float distsq, dist, lensq, inv;
    float *pt1, *pt2;

    dvec[0] = L2pt[0] - L1pt[0];
    dvec[1] = L2pt[1] - L1pt[1];
    dvec[2] = L2pt[2] - L1pt[2];
    v_cross[0] = L1dir[1] * L2dir[2] - L2dir[1] * L1dir[2];
    v_cross[1] = L1dir[2] * L2dir[0] - L1dir[0] * L2dir[2];
    v_cross[2] = L2dir[1] * L1dir[0] - L1dir[1] * L2dir[0];
    lensq = v_cross[2] * v_cross[2] + v_cross[1] * v_cross[1] + v_cross[0] * v_cross[0];
    if (lensq != 0.0f) {
        inv = 1.0 / lensq;
        pt1 = 0;
        pt2 = 0;
        scale_line1 = (v_cross[2] * L2dir[1] * dvec[0] + v_cross[1] * L2dir[0] * dvec[2]
                       + v_cross[0] * dvec[1] * L2dir[2] - v_cross[0] * L2dir[1] * dvec[2]
                       - v_cross[1] * dvec[0] * L2dir[2] - v_cross[2] * L2dir[0] * dvec[1]) * inv;
        if (scale_line1 <= 0.0f) {
            pt1 = L1pt;
        } else if (scale_line1 >= L1len) {
            near1[0] = L1len * L1dir[0] + L1pt[0];
            near1[1] = L1len * L1dir[1] + L1pt[1];
            near1[2] = L1len * L1dir[2] + L1pt[2];
            pt1 = near1;
        }
        scale_line2 = (v_cross[1] * L1dir[0] * dvec[2] + v_cross[2] * L1dir[1] * dvec[0]
                       + v_cross[0] * L1dir[2] * dvec[1] - v_cross[0] * L1dir[1] * dvec[2]
                       - v_cross[1] * L1dir[2] * dvec[0] - v_cross[2] * L1dir[0] * dvec[1]) * inv;
        if (scale_line2 <= 0.0f) {
            pt2 = L2pt;
        } else if (scale_line2 >= L2len) {
            near2[0] = L2len * L2dir[0] + L2pt[0];
            near2[1] = L2len * L2dir[1] + L2pt[1];
            near2[2] = L2len * L2dir[2] + L2pt[2];
            pt2 = near2;
        }
        if (pt1 || pt2) {
            if (pt1)
                distsq = PointLineDist(pt1, L2pt, L2dir, L2len, 0);
            else
                distsq = 1e21f;
            if (pt2)
                dist = PointLineDist(pt2, L1pt, L1dir, L1len, L1isect);
            else
                dist = 1e21f;
            if (distsq < dist) {
                L1isect[0] = pt1[0];
                L1isect[1] = pt1[1];
                L1isect[2] = pt1[2];
                return distsq;
            }
            return dist;
        }
        /* both nearest points inside their segments */
        L1isect[0] = scale_line1 * L1dir[0] + L1pt[0];
        L1isect[1] = scale_line1 * L1dir[1] + L1pt[1];
        L1isect[2] = scale_line1 * L1dir[2] + L1pt[2];
        {
            float n0 = scale_line2 * L2dir[0] + L2pt[0];
            float n1 = scale_line2 * L2dir[1] + L2pt[1];
            float n2 = scale_line2 * L2dir[2] + L2pt[2];
            dvec[0] = n0 - L1isect[0];
            dvec[1] = n1 - L1isect[1];
            dvec[2] = n2 - L1isect[2];
        }
    } else {
        /* parallel: project L2pt onto the first line */
        dist = dvec[1] * L1dir[1] + dvec[0] * L1dir[0] + dvec[2] * L1dir[2];
        if (dist < 0.0f) {
            dist = PointLineDist(L1pt, L2pt, L2dir, L2len, 0);
            L1isect[0] = L1pt[0];
            L1isect[1] = L1pt[1];
            L1isect[2] = L1pt[2];
            return dist;
        }
        if (dist >= L1len) {
            L1isect[0] = L1len * L1dir[0] + L1pt[0];
            L1isect[1] = L1len * L1dir[1] + L1pt[1];
            L1isect[2] = L1len * L1dir[2] + L1pt[2];
            return PointLineDist(L1isect, L2pt, L2dir, L2len, 0);
        }
        L1isect[0] = dist * L1dir[0] + L1pt[0];
        L1isect[1] = dist * L1dir[1] + L1pt[1];
        L1isect[2] = dist * L1dir[2] + L1pt[2];
        dvec[0] = L1isect[0] - L2pt[0];
        dvec[1] = L1isect[1] - L2pt[1];
        dvec[2] = L1isect[2] - L2pt[2];
    }
    return dvec[2] * dvec[2] + dvec[1] * dvec[1] + dvec[0] * dvec[0];
}

GDL_STATIC float LineLineDist3D2D(float *l1A, float *l1B, float *col, float *l2A, float *l2B, int onplane)
{
    float l2len;
    float l1len;
    float l1d[4];
    float l2d[4];
    float l2pt[4];
    float dist;
    float y;

    l1d[0] = l1B[0] - l1A[0];
    l1d[1] = l1B[1] - l1A[1];
    l1d[2] = l1B[2] - l1A[2];
    l2d[0] = l2B[0] - l2A[0];
    l2d[1] = l2B[1] - l2A[1];
    l2d[2] = l2B[2] - l2A[2];
    if (sqrt(l1d[0] * l1d[0] + l1d[2] * l1d[2]) < 0.001) {
        dist = PointLineDist2D(l1A, l2A, l2d, col);
        if (onplane)
            y = 0;
        else if (fabs(l1A[1]) <= fabs(l1B[1]))
            y = l1A[1];
        else
            y = l1B[1];
        col[1] = 0;
        return dist + y * y;
    }
    l2pt[0] = l2A[0];
    l2pt[2] = l2A[2];
    l2pt[1] = 0;
    l2d[1] = 0;
    l2len = SlowNormalVector(l2d);
    l1len = SlowNormalVector(l1d);
    return LineLineDist(l2pt, l2d, l2len, col, l1A, l1d, l1len);
}

GDL_STATIC void WorldVectorNorm(float bv0, float bv1, float bv2, float *uvec, float *n, float s)
{
    float n1 = n[1];
    float n0, n0s, n2, n2s;

    if (n1 > 0.999999) {
        uvec[0] = bv0;
        uvec[1] = bv1;
        uvec[2] = bv2;
    } else if (n1 < -0.999999) {
        uvec[0] = bv0;
        uvec[1] = -bv1;
        uvec[2] = -bv2;
    } else {
        n0 = n[0];
        n0s = n0 * s;
        n2 = n[2];
        n2s = n2 * s;
        uvec[0] = n0 * bv1 - n0s * n1 * bv2 - n2s * bv0;
        uvec[1] = (1.0f - n1 * n1) * bv2 * s + n1 * bv1;
        uvec[2] = n0s * bv0 - n2s * n1 * bv2 + n2 * bv1;
    }
}

GDL_STATIC void BodyVectorNorm(float *uvec, float *bodvec, float *n, float s)
{
    float n1;
    float n2s;
    float n0s;
    float u0, u1, u2;
    float n0, n2;

    n1 = n[1];
    if (n1 > 0.999999) {
        bodvec[0] = uvec[0];
        bodvec[1] = uvec[1];
        bodvec[2] = uvec[2];
    } else if (n1 < -0.999999) {
        bodvec[0] = uvec[0];
        bodvec[1] = -uvec[1];
        bodvec[2] = -uvec[2];
    } else {
        u0 = uvec[0];
        u1 = uvec[1];
        u2 = uvec[2];
        n0 = n[0];
        n0s = n0 * s;
        n2 = n[2];
        n2s = n2 * s;
        bodvec[0] = n0s * u2 - n2s * u0;
        bodvec[1] = n2 * u2 + n0 * u0 + u1 * n1;
        bodvec[2] = (1.0f - n1 * n1) * u1 * s - (n2s * u2 + n0s * u0) * n1;
    }
}

/* The three edge tests of BTriLineCol: > 0 is outside that edge. */
#define BTRI_EDGE1(px, pz) (v2[0] * (pz) - v2[2] * (px))
#define BTRI_EDGE2(px, pz) ((v3[0] - v2[0]) * ((pz) - v2[2]) - (v3[2] - v2[2]) * ((px) - v2[0]))
#define BTRI_EDGE3(px, pz) (-(((pz) - v3[2]) * v3[0]) - -(((px) - v3[0]) * v3[2]))

/* BTriLineCol (0x21C80, non-matching): TriLineCol for a sphere of radius
 * rad swept along TColFirstP-TColLastP. Returns the squared distance from
 * the line to the triangle, or -1 when it is more than rad; col gets the
 * nearest point on the triangle in world space. */
float BTriLineCol(struct coltri *tri, float *col, float rad)
{
    float mindistsq;
    float dz1;
    float tmp[4];
    float v3[4];
    float tpA[4];
    float tpz, tpx;
    float tcol[4];
    float tpB[4];
    float v2[4];
    float ttcol[4];
    float dx1;
    float sqrad;
    float v1[4];
    float v0[4];
    float norm[4];
    float sum, t, d;
    int crossed, first;
    int insideA, which;

    v1[0] = tri->V1[0];
    v1[1] = tri->V1[1];
    v1[2] = tri->V1[2];
    norm[0] = tri->norm[0];
    norm[1] = tri->norm[1];
    norm[2] = tri->norm[2];
    tmp[0] = TColFirstP[0] - v1[0];
    tmp[1] = TColFirstP[1] - v1[1];
    tmp[2] = TColFirstP[2] - v1[2];
    tpx = 0;
    tpz = 0;
    mindistsq = 0;
    BodyVectorNorm(tmp, tpA, norm, tri->scale);
    if (tpA[1] < 0.0)
        return -1.0f;
    tmp[0] = TColLastP[0] - v1[0];
    tmp[1] = TColLastP[1] - v1[1];
    tmp[2] = TColLastP[2] - v1[2];
    BodyVectorNorm(tmp, tpB, norm, tri->scale);
    if (tpA[1] < tpB[1])
        return -1.0f;
    sqrad = rad * rad;
    if ((tpA[1] > 0.0 && tpB[1] > 0.0) || (tpA[1] < 0.0 && tpB[1] < 0.0)) {
        /* both ends on one side of the plane: they must reach within rad */
        if ((tpA[1] > rad && tpB[1] > rad) || (tpA[1] < -rad && tpB[1] < -rad))
            return -1.0f;
        crossed = 0;
    } else {
        /* the line crosses the plane at (tpx, tpz) */
        crossed = 1;
        dx1 = tpB[0] - tpA[0];
        dz1 = tpB[2] - tpA[2];
        if (fqdist(dx1, dz1) > 0.001) {
            sum = fabs(tpA[1]) + fabs(tpB[1]);
            if (sum == 0.0) {
                crossed = 0;
            } else {
                t = fabs(tpA[1]) / sum;
                tpx = dx1 * t + tpA[0];
                tpz = t * dz1 + tpA[2];
            }
        } else {
            tpx = tpA[0];
            tpz = tpA[2];
        }
    }
    v2[0] = tri->v2x * 0.015625;
    v2[2] = tri->v2z * 0.015625;
    v3[0] = tri->v3x * 0.015625;
    v3[2] = tri->v3z * 0.015625;
    v0[0] = 0;
    v0[1] = 0;
    v0[2] = 0;
    if (crossed) {
        /* the distance to the nearest edge the crossing point is outside of;
         * first: none taken yet */
        first = 1;
        if (BTRI_EDGE1(tpx, tpz) > 0.0) {
            mindistsq = LineLineDist3D2D(tpA, tpB, tcol, v0, v2, 1);
            first = 0;
        }
        if (BTRI_EDGE2(tpx, tpz) > 0.0) {
            d = LineLineDist3D2D(tpA, tpB, ttcol, v2, v3, 1);
            if (first || d < mindistsq) {
                mindistsq = d;
                tcol[0] = ttcol[0];
                tcol[1] = ttcol[1];
                tcol[2] = ttcol[2];
            }
            first = 0;
        }
        if (BTRI_EDGE3(tpx, tpz) > 0.0) {
            d = LineLineDist3D2D(tpA, tpB, ttcol, v0, v3, 1);
            if (first || d < mindistsq) {
                mindistsq = d;
                tcol[0] = ttcol[0];
                tcol[1] = ttcol[1];
                tcol[2] = ttcol[2];
            }
            first = 0;
        }
        if (first) {
            /* over the triangle: the point itself, at distance 0 */
            tcol[0] = tpx;
            tcol[2] = tpz;
            tcol[1] = 0;
output:
            if (col) {
                WorldVectorNorm(tcol[0], tcol[1], tcol[2], col, norm, tri->scale);
                col[0] = v1[0] + col[0];
                col[1] = v1[1] + col[1];
                col[2] = v1[2] + col[2];
            }
            return mindistsq;
        }
    } else {
        /* the end nearer the plane (both when level) over the triangle;
         * first here says whether tpB is */
        first = 1;
        insideA = 1;
        if (fabs(tpA[1]) < fabs(tpB[1]))
            which = 1;
        else if (tpA[1] == tpB[1])
            which = 3;
        else
            which = 2;
        if (BTRI_EDGE1(tpA[0], tpA[2]) > 0.0) {
            insideA = 0;
            if (!(which & 2))
                goto edges;
        }
        if (BTRI_EDGE1(tpB[0], tpB[2]) > 0.0) {
            first = 0;
            if (!(which & 1))
                goto over;
        }
        if (BTRI_EDGE2(tpA[0], tpA[2]) > 0.0) {
            insideA = 0;
            if (!(which & 2))
                goto over;
        }
        if (BTRI_EDGE2(tpB[0], tpB[2]) > 0.0) {
            first = 0;
            if (!(which & 1))
                goto over;
        }
        if (BTRI_EDGE3(tpA[0], tpA[2]) > 0.0) {
            insideA = 0;
            if (!(which & 2))
                goto over;
        }
        if (BTRI_EDGE3(tpB[0], tpB[2]) > 0.0)
            first = 0;
over:
        if (insideA && (which & 1)) {
            tcol[0] = tpA[0];
            tcol[2] = tpA[2];
            tcol[1] = 0;
            goto output;
        }
        if (first && (which & 2)) {
            tcol[0] = tpB[0];
            tcol[2] = tpB[2];
            tcol[1] = 0;
            goto output;
        }
edges:
        /* the distance to the nearest edge */
        mindistsq = LineLineDist3D2D(tpA, tpB, tcol, v0, v2, 0);
        d = LineLineDist3D2D(tpA, tpB, ttcol, v2, v3, 0);
        if (d < mindistsq) {
            mindistsq = d;
            tcol[0] = ttcol[0];
            tcol[1] = ttcol[1];
            tcol[2] = ttcol[2];
        }
        d = LineLineDist3D2D(tpA, tpB, ttcol, v0, v3, 0);
        if (d < mindistsq) {
            mindistsq = d;
            tcol[0] = ttcol[0];
            tcol[1] = ttcol[1];
            tcol[2] = ttcol[2];
        }
    }
    if (mindistsq > sqrad)
        return -1.0f;
    goto output;
}
#undef BTRI_EDGE1
#undef BTRI_EDGE2
#undef BTRI_EDGE3

int TriLineCol(struct coltri *tri, float *col)
{
    float b1[4];
    float v1[4];
    float d[4];
    float b2[4];
    float n[4];
    float dx, dz;
    float sum, t;
    float x, z;
    float p2x, p2z, p3x, p3z;

    v1[0] = tri->V1[0];
    v1[1] = tri->V1[1];
    v1[2] = tri->V1[2];
    n[0] = tri->norm[0];
    n[1] = tri->norm[1];
    n[2] = tri->norm[2];
    d[0] = TColFirstP[0] - v1[0];
    d[1] = TColFirstP[1] - v1[1];
    d[2] = TColFirstP[2] - v1[2];
    BodyVectorNorm(d, b1, n, tri->scale);
    if (b1[1] < 0.0)
        return 0;
    d[0] = TColLastP[0] - v1[0];
    d[1] = TColLastP[1] - v1[1];
    d[2] = TColLastP[2] - v1[2];
    BodyVectorNorm(d, b2, n, tri->scale);
    if (b1[1] < b2[1])
        return 0;
    if (b1[1] > 0.0 && b2[1] > 0.0)
        return 0;
    if (b1[1] < 0.0 && b2[1] < 0.0)
        return 0;
    dx = b2[0] - b1[0];
    dz = b2[2] - b1[2];
    if (fqdist(dx, dz) > 0.01) {
        sum = fabs(b1[1]) + fabs(b2[1]);
        if (sum == 0.0f)
            t = fabs(b1[1]) * 1000.0;
        else
            t = fabs(b1[1]) / sum;
        x = dx * t + b1[0];
        z = t * dz + b1[2];
    } else {
        x = b1[0];
        z = b1[2];
    }
    p2x = tri->v2x * 0.015625;
    p2z = tri->v2z * 0.015625;
    p3x = tri->v3x * 0.015625;
    p3z = tri->v3z * 0.015625;
    if (p2x * z - p2z * x > 0.0)
        return 0;
    if ((p3x - p2x) * (z - p2z) - (p3z - p2z) * (x - p2x) > 0.0)
        return 0;
    if (-((z - p3z) * p3x) - -((x - p3x) * p3z) > 0.0)
        return 0;
    if (col) {
        WorldVectorNorm(x, 0, z, col, n, tri->scale);
        col[0] = v1[0] + col[0];
        col[1] = v1[1] + col[1];
        col[2] = v1[2] + col[2];
    }
    return 1;
}
