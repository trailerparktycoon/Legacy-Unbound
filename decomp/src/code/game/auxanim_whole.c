#include "shared/mb_node.h"
#include "shared/mb_model.h"

struct objanim {
    char mbdesc[32];   /* 0x00 */
    int mbidx;         /* 0x20 */
    short nframes;     /* 0x24 */
    short startframe;  /* 0x26 */
}; /* 0x28 */

struct objanimheader {
    int oanims;        /* 0x00: offset of the objanim array from the header */
    int numoanims;     /* 0x04 */
};

#ifndef GAME_TEXMOD_DEFINED
#define GAME_TEXMOD_DEFINED
struct texmod {
    short atree;          /* 0x00 */
    short seqidx;         /* 0x02 */
    char name[32];        /* 0x04 */
    char sourcename[32];  /* 0x24 */
    int texidx;           /* 0x44 */
    int sourceidx;        /* 0x48 */
    short nframes;        /* 0x4C */
    short startframe;     /* 0x4E */
    int rate;             /* 0x50 */
    int frame;            /* 0x54 */
}; /* 0x58 */
#endif

struct ROMTEXSHIFT {
    float uscale;
    float uadd;
    float vscale;
    float vadd;
};

struct WORLDPSYS;



extern unsigned int AFrame;
extern struct ROMTEXSHIFT MB_tex_shift_tex[0x40];

extern char lbl_00118A8C[];
extern char lbl_00118AB4[];
extern char lbl_00118AE0[];
extern char lbl_00118B04[];
extern char lbl_00118B20[];

int abs(int n);
void AudioEndGame(void);
void FatalErrorC(char *fmt, int code);
int MBOX_FindObject_Sub(char *string, int model_min, int model_max, int err);
int MBOX_FindTexture_Sub(char *name, struct TEXDEF **tex, int mbidx_min, int mbidx_max, int err);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
void MBTreeSetFlags(struct mbnode *node, int flags, int mask);
void MBTreeClearFlags(struct mbnode *node, int flags, int mask);
void MBSetObject(struct mbnode *node, int idx);
void MBClearTexscroll(void);
void MBTreeSetUVScaleAdd(struct mbnode *node, float uscale, float uadd, float vscale, float vadd, int subtree);
void MBTreeSetAlpha(struct mbnode *node, int alpha, int subtree);
void MBTreeSetAltTex(struct mbnode *node, int texchangeidx, int texaltidx, int subtree);
ROMTEX *MBGetRomTexture(int idx);
void MBSetRomTexture(int idx, ROMTEX *tex);
void MBCopyTexture(unsigned int srcidx, unsigned int dstidx);
/* mb_particle.cpp. The name is a pointer: passed as an int 0, 64-bit
 * Windows set only the low half of its stack slot. */
void *MBNewWorldPsys(float (*mtx)[4], struct mbnode *parent, struct WORLDPSYS *wpsys,
                    int dynamic, char *name, float *dir);

#define LERP(t, a, b) ((a) + ((b) - (a)) * (t))

/* The PDB lists frac, mf2 and invmf in stack slots; start, end and scale
 * were register-only. */
static float CalcTexScroll(int iframe, float fframe, float mframe, float nframes, float *scalep)
{
    float frac;
    float start;
    float end;
    float scale;
    float mf2;
    float invmf;
    int clamp = 0;
    if (mframe > nframes) {
        mframe = nframes;
        clamp = 1;
    }
    if (mframe == 0.0) {
        start = (float)(iframe % (int)nframes) / nframes;
        scale = 0.0f;
    } else {
        if (fframe <= 0.0) {
            start = 0.0f;
            end = 0.0f;
        } else if (fframe < mframe) {
            invmf = 1.0 / mframe;
            mf2 = nframes * invmf;
            start = LERP(fframe * invmf, -mf2 * 2.0, 1.0 - mf2);
            end = 1.0f;
        } else if (clamp) {
            start = 0.0f;
            end = 1.0f;
        } else if (fframe < nframes) {
            mf2 = (float)(1.0 / mframe) * nframes;
            frac = (fframe - mframe) / (nframes - mframe);
            start = LERP(frac, 1.0 - mf2, 0.0);
            end = LERP(frac, 1.0, mf2);
        } else if (mframe + nframes > fframe) {
            invmf = 1.0 / mframe;
            start = (fframe - nframes) * invmf;
            end = invmf * nframes;
        } else {
            start = 1.0f;
            end = (float)(1.0 / mframe) * nframes;
        }
        scale = end - start;
    }
    if (scalep)
        *scalep = scale;
    return start;
}

void DoTexScrollSub(struct mbnode *node, struct texmod *texmod, int iframe, int idx, int V)
{
    float scale;
    float scroll;
    scroll = CalcTexScroll(iframe, (float)(iframe - texmod->startframe), (float)texmod->rate,
                           (float)texmod->nframes, &scale);
    if (V)
        MBTreeSetUVScaleAdd(node, 1.0f, 0.0f, scale, scroll, 1);
    else
        MBTreeSetUVScaleAdd(node, scale, scroll, 1.0f, 0.0f, 1);
}

void DoTexFadeSub(struct mbnode *node, struct texmod *texmod, int iframe, int idx, int fadeout)
{
    float fframe;
    float nframes;
    float v;
    fframe = (float)(iframe - texmod->startframe);
    nframes = (float)texmod->nframes;
    if (!(fframe <= 0.0f) && !(nframes <= 0.0)) {
        if (fframe >= nframes)
            v = 1.0f;
        else
            v = fframe / nframes;
    } else {
        v = 0.0f;
    }
    if (!fadeout)
        v = 1.0 - v;
    MBTreeSetAlpha(node, (int)(v * 255.0), 1);
}

void DoTexScroll2Sub(struct texmod *texmod, int iframe, int idx, int V)
{
    float fframe;
    float mul;
    float nframes;
    float r;
    fframe = (float)(iframe - texmod->startframe);
    nframes = (float)texmod->nframes;
    mul = 1.0f;
    if (nframes < 0.0f) {
        nframes = -nframes;
        mul = -1.0f;
    }
    r = CalcTexScroll(iframe, fframe, 0.0f, nframes, 0) * mul;
    if (V)
        MB_tex_shift_tex[idx].vadd = r;
    else
        MB_tex_shift_tex[idx].uadd = r;
}

void DoTexModSeqSub(struct mbnode *node, struct texmod *texmod, int frame)
{
    int f;
    if (!texmod)
        return;
    switch (texmod->sourceidx) {
    case -2:
        DoTexScrollSub(node, texmod, frame, texmod->seqidx, 0);
        break;
    case -3:
        DoTexScrollSub(node, texmod, frame, texmod->seqidx, 1);
        break;
    case -4:
        DoTexFadeSub(node, texmod, frame, texmod->seqidx, 0);
        break;
    case -5:
        DoTexFadeSub(node, texmod, frame, texmod->seqidx, 1);
        break;
    case -6:
        break;
    default:
        f = frame - texmod->startframe;
        if (f < 0) {
            f = 0;
        } else {
            if (texmod->rate > 0)
                f /= texmod->rate;
            if (f >= texmod->nframes)
                f = texmod->nframes - 1;
        }
        MBTreeSetAltTex(node, texmod->texidx & 0xFFFF, texmod->sourceidx + f, 1);
        break;
    }
}

#if 0 /* Parked: the original loads seqidx into eax and frame into edx for DoTexScroll2Sub */
void DoTexModSub(struct texmod *texmod)
{
    int texidx = texmod->texidx;
    int f;
    int n;
    if (texidx < 0)
        return;
    if (texmod->rate > 0 && AFrame % texmod->rate)
        return;
    f = ++texmod->frame;
    n = texmod->nframes;
    if (n < 0)
        n = -n;
    if (f >= n)
        texmod->frame = 0;
    switch (texmod->sourceidx) {
    case -6:
        break;
    case -3:
        DoTexScroll2Sub(texmod, texmod->frame, texmod->seqidx, 1);
        break;
    case -2:
        DoTexScroll2Sub(texmod, texmod->frame, texmod->seqidx, 0);
        break;
    default:
        MBSetRomTexture(texidx, MBGetRomTexture(texmod->sourceidx + texmod->frame));
        break;
    }
}
#endif
