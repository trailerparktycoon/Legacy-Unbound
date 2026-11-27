/* code\game\sfx.c, fifth part: 0x7A270-0x7A3C0 (SfxSetPhysics, SfxSetStreak). */
#include "game/sfx.h"

double atan2(double, double);
#pragma intrinsic(atan2)

void YawMat3(float angle, struct fxnode *node);

void *MBNewPoly(struct fxnode *node, int nverts, int tex, float (*xyz)[3]);
void MBPolyInstSetColorAlpha(void *poly, unsigned int color, int alpha);

void SfxSetPhysics(int idx, float *dir, float *vel, float size, float speed)
{
    struct effect *e;
    float yaw;

    if (idx < 0)
        return;
    e = &Effects[idx];
    if (dir) {
        yaw = atan2(dir[0], dir[2]);
        e->dir[0] = dir[0];
        e->dir[1] = dir[1];
        e->dir[2] = dir[2];
        if (e->node)
            YawMat3(yaw, e->node);
    }
    if (vel) {
        e->vel[0] = vel[0];
        e->vel[1] = vel[1];
        e->vel[2] = vel[2];
    }
    if (size >= 0.0)
        e->target = size;
    if (speed >= 0.0)
        e->speed = speed;
}

void SfxSetStreak(int idx, int tex, unsigned int color, int alpha, float val, float streak)
{
    struct effect *e;
    void *poly;

    if (idx < 0)
        return;
    e = &Effects[idx];
    e->flags |= 0x40000;
    poly = MBNewPoly(0, 4, tex, 0);
    e->poly = poly;
    if (poly)
        MBPolyInstSetColorAlpha(poly, color, alpha);
    e->streak = streak;
    if (val > 0.0)
        e->streakval = val;
    else
        e->streakval = e->speed;
}
