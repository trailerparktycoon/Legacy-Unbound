// code\mb\mb_blit.cpp, third run: MBBlitOrder to MBBlitGetPos.
extern "C" {
#include "shared/mb_node.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"
}

#undef Errorf
#define Errorf ((void (*)(...))AudioEndGame)

// A temp quad's slot; the PDB has no type for TempQuadList (0x24 bytes per
// entry), though the code writes a blitinst through it.
struct tempquad { unsigned int w[9]; };

extern "C" {
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);
// Called with the texture index only in this file.
ROMTEX *MBGetRomTexture(unsigned int texidx);

extern float unitmat[4][4];
extern int MBKeepTempBlits;
extern int DidTempBlits;
extern int DidTempQuads;
extern int NumTempQuads;
extern int NumTempBlits;
extern int NumBlitInsts;
extern blitinst BlitInstanceList[0x180];
extern tempquad TempQuadList[0x100];
extern struct mbnode *MBBlitFirstNode;
extern struct mbnode *MBBlitDefaultNode;
extern struct mbnode *MBBlitLastNode;

extern char lbl_0012CA60[];
extern char lbl_0012CA8C[];
}

static inline void MBInitBlit(blitinst *blit)
{
    blit->flags = 0;
    blit->prev = 0;
    blit->next = 0;
    blit->tex_idx = -1;
    blit->argb[0] = 0x80808080;
    blit->argb[1] = 0x80808080;
    blit->argb[2] = 0x80808080;
    blit->argb[3] = 0x80808080;
}

extern "C" void MBBlitOrder(blitinst *first, blitinst *second)
{
    blitinst *next;

    if (first->node != second->node) {
        Errorf(lbl_0012CA60);
        return;
    }
    if (second->prev) {
        second->prev->next = second->next;
        if (second->next)
            second->next->prev = second->prev;
    } else {
        second->node->data.p = second->next;
        if (second->next)
            second->next->prev = 0;
    }
    next = first->next;
    second->next = next;
    if (next)
        next->prev = second;
    second->prev = first;
    first->next = second;
}

static inline struct mbnode *MBNewBlitNode(struct mbnode *parent)
{
    struct mbnode *node = MBNewNode(parent, unitmat, 0xd);

    if (node) {
        node->flags = 0;
        node->data.p = 0;
        node->index = 0;
    }
    return node;
}

extern "C" void MBInitBlits(int create)
{
    int i;

    for (i = 0; i < 0x1500; i++)
        ((unsigned int *)BlitInstanceList)[i] = 0;
    BlitInstanceList[0].tex_idx = -1;
    NumBlitInsts = 0;
    if (create) {
        MBBlitFirstNode = MBNewBlitNode(0);
        MBBlitFirstNode->flags |= 4;
        MBBlitDefaultNode = MBNewBlitNode(0);
        MBBlitDefaultNode->flags |= 4;
        MBBlitLastNode = MBNewBlitNode(0);
        MBBlitLastNode->flags |= 4;
    } else {
        MBBlitFirstNode = 0;
        MBBlitDefaultNode = 0;
        MBBlitLastNode = 0;
    }
    NumTempQuads = 0;
    DidTempQuads = 0;
    NumTempBlits = 0;
    DidTempBlits = 0;
    MBKeepTempBlits = 0;
}

extern "C" blitinst *MBNewTempQuad(void)
{
    blitinst *blit;

    if (NumTempQuads >= 0x100)
        FatalErrorC(lbl_0012CA8C, 0x800000);
    NumTempQuads++;
    blit = (blitinst *)&TempQuadList[NumTempQuads - 1];
    MBInitBlit(blit);
    return blit;
}

extern "C" unsigned int MBBlitGetFlags(blitinst *blit)
{
    return blit->flags;
}

extern "C" void MBBlitSetHide(blitinst *blit, int hide)
{
    if (hide)
        blit->flags |= 1;
    else
        blit->flags &= ~1;
}

extern "C" int MBBlitGetHide(blitinst *blit)
{
    return blit->flags & 1;
}

extern "C" void MBBlitSetSize(blitinst *blit, int width, int height)
{
    PBGLOBAL *pbg_p = pbg;
    int flags = 0;
    ROMTEX *rt;

    if (width < 0 || height < 0) {
        rt = MBGetRomTexture(blit->tex_idx);
        if (width < 0) {
            width = rt->Width;
            if ((rt->Flags & 1) && !(blit->flags & 0x1000000))
                width <<= 1;
            flags = 0x400;
        }
        if (height < 0) {
            height = rt->Height;
            if ((rt->Flags & 1) && !(blit->flags & 0x1000000))
                height <<= 1;
            flags |= 0x800;
        }
    }
    if (width) {
        if (blit->flags & 0x40)
            width <<= 4;
        else
            width = width * pbg_p->blit_p->scale_x;
        blit->flags &= ~0x400;
        blit->width = width;
    }
    if (height) {
        if (blit->flags & 0x140)
            height <<= 4;
        else
            height = height * pbg_p->blit_p->scale_y;
        blit->flags &= ~0x800;
        blit->height = height;
    }
    blit->flags |= flags;
}

extern "C" void MBBlitGetSize(blitinst *blit, int *wp, int *hp)
{
    PBGLOBAL *pbg_p = pbg;
    int w, h;

    if (wp) {
        w = blit->width;
        if (blit->flags & 0x40)
            w >>= 4;
        else
            w = w / pbg_p->blit_p->scale_x;
        *wp = w;
    }
    if (hp) {
        h = blit->height;
        if (blit->flags & 0x140)
            h >>= 4;
        else
            h = h / pbg_p->blit_p->scale_y;
        *hp = h;
    }
}

extern "C" void MBBlitScaleSize(blitinst *blit, float scalex, float scaley)
{
    float oldw, w, oldh, h;

    if (scalex > 0.0) {
        oldw = blit->width;
        w = (int)(oldw * scalex + 0.5);
        if (blit->flags & 0x1000)
            blit->x += (int)((w - oldw) * -0.5);
        blit->width = w;
    }
    if (scaley > 0.0) {
        oldh = blit->height;
        h = (int)(oldh * scaley + 0.5);
        if (blit->flags & 0x1000)
            blit->y += (int)((h - oldh) * -0.5);
        blit->height = h;
    }
}

extern "C" void MBBlitSetY(blitinst *blit, int y)
{
    if (blit->flags & 0x40)
        y <<= 4;
    else
        y = y * pbg->blit_p->scale_y;
    blit->y = y;
}

extern "C" void MBBlitSetZ(blitinst *blit, float z)
{
    if (z >= 0.0)
        blit->z = (float)(int)(z * 32.0);
    else
        blit->z = (int)z + 0x1000000;
}

extern "C" void MBBlitSetPos(blitinst *blit, int x, int y, float z)
{
    PBGLOBAL *pbg_p = pbg;
    int fixed = blit->flags & 0x40;

    if (fixed)
        x <<= 4;
    else
        x = x * pbg_p->blit_p->scale_x;
    blit->x = x;
    if (fixed)
        y <<= 4;
    else
        y = y * pbg_p->blit_p->scale_y;
    blit->y = y;
    if (z >= 0.0)
        blit->z = (float)(int)(z * 32.0);
}

extern "C" void MBBlitGetPos(blitinst *blit, int *xp, int *yp, float *zp)
{
    PBGLOBAL *pbg_p = pbg;
    int x, y;
    float rx, ry;

    if (xp) {
        x = blit->x;
        rx = x >= 0 ? 0.5 : -0.5;
        *xp = (blit->flags & 0x40) ? x << 4 : (int)(float)(x / pbg_p->blit_p->scale_x + rx);
    }
    if (yp) {
        y = blit->y;
        ry = y >= 0 ? 0.5 : -0.5;
        *yp = (blit->flags & 0x40) ? y << 4 : (int)(float)(y / pbg_p->blit_p->scale_y + ry);
    }
    if (zp)
        *zp = (float)blit->z * (1.0 / 32.0);
}

// MBBlitSetTex is mb_blit.4b.c (C, not matching yet).
