/* code\game\sfx.c: 0x7B5D0-0x7B8C0 (_StartExplosion), on game/effect.h's
 * struct effect. Not matching (nonmatching.txt), 752 of 752 bytes: the
 * original keeps the matrix in esi (loaded after the type test), the position
 * in ebp and the effect index in edi; ours puts them in ebp, edi and esi. */
#include "game/effect.h"
#include "shared/mb_node.h"

extern struct effect Effects[];
extern float light_color[];
extern float fvector[4];
extern int lbl_00BD4C00;
#define CurWorld lbl_00BD4C00

int StartFXMissile(int type, float *pos, float *dir, float maxlen, int flags,
                   short hit, int hita, int hitb);
int StartFXSub(int type, float *pos, float maxlen, int flags, int mbflags);
int StartFirework(float *pos, float *vel, float maxlen, float maxrad, int avgnum);
void ScaleFX(int idx, float x, float y, float z);
void SfxSetMat(int idx, float (*mat)[4], float *pos);
void SfxSetMorph(int idx, int fxmorph, int fxmorph2, float morphtime);
void SfxSetLight(int idx, float light, float *v);
void MBTreeSetFlags(struct mbnode *node, int flags, int subtree);
float Random(float max);
void YawVec3(float *src, float *dst, float yaw);
void PitchVec3(float *src, float *dst, float pitch);

int StartExplosion(float (*mat)[4], float amt, int type)
{
    float vel[3];
    float maxlen;
    float pitch;
    float yaw;
    float speed;
    float rad;
    float *pos = mat[3];
    int flags;
    int fx;
    int i;
    int fxtype;

    fxtype = type;
    if (type == 0x1d)
        fxtype = 0x16;
    fx = StartFXMissile(fxtype, pos, 0, 0, 0x2b, 0, 4, 0);
    switch (type) {
    case 0x1d:
        flags = 0x421;
        rad = 12.0f;
        ScaleFX(fx, 2.5f, 1.0f, 2.5f);
        Effects[fx].node->mat[3][1] += 3.0;
        SfxSetMat(StartFXSub(0x1d, pos, 0, 0, 0), mat, pos);
        break;
    case 0x18:
        flags = 0x421;
        rad = 12.0f;
        ScaleFX(fx, 1.75f, 1.0f, 1.75f);
        Effects[fx].node->mat[3][1] += 2.0;
        break;
    case 0x17:
        flags = 0x11;
        rad = 4.0f;
        break;
    case 0x19:
        flags = 0x800;
        rad = 6.5f;
        SfxSetMorph(fx, 0x1a, 0x1b, 4.0f);
        ScaleFX(fx, 3.5f, 1.0f, 3.5f);
        break;
    default:
        flags = 0x421;
        rad = 6.0f;
        if (Effects[fx].node) {
            MBTreeSetFlags(Effects[fx].node, 8, 0);
            Effects[fx].node->scale[0] = 1.5f;
            Effects[fx].node->scale[1] = 1.0f;
            Effects[fx].node->scale[2] = 1.5f;
        }
        break;
    }
    if (flags & 1)
        SfxSetLight(fx, rad + rad, light_color);
    if (fx >= 0) {
        struct effect *e = &Effects[fx];

        if ((flags & 0xf) >= 5)
            flags &= ~0xc;
        e->damage = amt;
        e->damagetype = flags;
        e->damageradius = rad;
        e->damagedelay = 0;
        e->owner = 0;
    }
    if (CurWorld == 10 && type == 0x18) {
        for (i = 0; i < 3; i++) {
            maxlen = Random(0.5f) + 0.6;
            speed = Random(3.0f) + 6.0;
            yaw = Random(6.2831855f) - 3.141592654;
            pitch = Random(0.5235988f) + 3.141592654 / 3;
            YawVec3(fvector, vel, yaw);
            PitchVec3(vel, vel, -pitch);
            vel[0] *= speed;
            vel[1] *= speed;
            vel[2] *= speed;
            StartFirework(pos, vel, maxlen, 6.0f, 0xb4);
        }
    }
    return fx;
}
