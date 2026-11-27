/* code\game\sfx.c: _UpdateFXStreak (0x79D60-0x79FD6), a register-argument
 * static (esi, edi) that rebuilds a streak effect's quad. Not matching
 * (nonmatching.txt): the original keeps -w0 in a register for its first use
 * (fchs, fst) and loads the shaft offsets before the side vector, ours stores
 * it and reloads, 10 bytes longer. Its caller is in
 * ProcessEffects, in another unit, so this one carries a caller that cc.py
 * drops (it lies outside the unit), as sfx.12.c does for ZeroEffect. */
#include "shared/gdl_static.h"

struct polyinst;

/* The fields read here, of the PDB's struct effect (0xF0 bytes). */
struct effect {
    char pad00[0x68];
    float endtime;                           /* 0x68 */
    float maxtime;                           /* 0x6C */
    char pad70[0x10];
    float vel[3];                            /* 0x80 */
    char pad8c[0x48];
    struct polyinst *streak;                 /* 0xD4 */
    float streakfwdmul;                      /* 0xD8 */
    float streakscale;                       /* 0xDC */
    char pade0[0x10];
}; /* 0xF0 */

extern float ATime;
extern float lbl_00BEB604[3];                /* camera 0's z axis */

float NormalVector(float *v);
void MBPolyInstUpdateVerts(struct polyinst *poly, int n, float *verts);

GDL_STATIC void UpdateFXStreak(struct effect *e, float *pos)
{
    float w0, w1, len, s, maxlen;
    float side[3];
    float dir[3];
    float c[3];
    float b[3];
    float verts[4][3];

    w0 = e->streakscale * 0.8;
    w1 = e->streakscale * 0.1;
    maxlen = e->streakscale * 0.49999999949999996;
    len = e->maxtime - (e->endtime - ATime);
    if (len > maxlen)
        len = maxlen;
    dir[0] = e->vel[0];
    dir[1] = e->vel[1];
    dir[2] = e->vel[2];
    NormalVector(dir);
    side[0] = lbl_00BEB604[2] * dir[1] - lbl_00BEB604[1] * dir[2];
    side[1] = lbl_00BEB604[0] * dir[2] - lbl_00BEB604[2] * dir[0];
    side[2] = lbl_00BEB604[1] * dir[0] - lbl_00BEB604[0] * dir[1];
    s = NormalVector(side);
    if (s < 0 && s > -0.25)
        s = -0.25f;
    else if (s >= 0 && s < 0.25)
        s = 0.25f;
    side[0] *= s;
    side[1] *= s;
    side[2] *= s;
    b[0] = e->vel[0] * (e->streakfwdmul * 0.0333333333) + pos[0];
    b[1] = e->vel[1] * (e->streakfwdmul * 0.0333333333) + pos[1];
    b[2] = e->vel[2] * (e->streakfwdmul * 0.0333333333) + pos[2];
    len = -len;
    c[0] = len * e->vel[0] + pos[0];
    c[1] = len * e->vel[1] + pos[1];
    c[2] = len * e->vel[2] + pos[2];
    verts[0][0] = side[0] * w1 + c[0];
    verts[0][1] = side[1] * w1 + c[1];
    verts[0][2] = side[2] * w1 + c[2];
    verts[1][0] = side[0] * w0 + b[0];
    verts[1][1] = side[1] * w0 + b[1];
    verts[1][2] = side[2] * w0 + b[2];
    verts[2][0] = side[0] * (w0 = -w0) + b[0];
    verts[2][1] = w0 * side[1] + b[1];
    verts[2][2] = w0 * side[2] + b[2];
    w1 = -w1;
    verts[3][0] = w1 * side[0] + c[0];
    verts[3][1] = w1 * side[1] + c[1];
    verts[3][2] = w1 * side[2] + c[2];
    MBPolyInstUpdateVerts(e->streak, 4, verts[0]);
}

#ifdef _MSC_VER
/* Caller, dropped by cc.py. */
void ProcessEffects(struct effect *e, float *pos)
{
    UpdateFXStreak(e, pos);
}
#endif
