// code\mb\mb_poly.cpp: PolyXfrmVerts to MBInitPolys.
extern "C" {
#include "shared/mb_node.h"
#include "shared/mb_model.h"
#include "mb/mb_window.h"
#include "mb/mb_poly.h"
}

extern "C" {
// Debug prints, empty in the retail build and folded into AudioEndGame.
void AudioEndGame(...);

void MulVec4Mat4(float *vin, float *vout, float (*M)[4]);
ROMTEX *MBGetRomTexture(int texidx);
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);

extern float unitmat[4][4];

extern char lbl_0012E0E0[];     // "PolyInstanceList Full"
extern char lbl_0012E0F8[];     // "PolyInstanceList Vertlist Full"
extern char lbl_0012E118[];     // "PolyHeaderList Full"
extern const float stvals[2][4][2];
}

extern "C" void PolyXfrmVerts(PolyVert *verts, int nverts)
{
    float xpos[4];
    float invw;
    PBGLOBAL *g = pbg;
    unsigned int x, y;
    int i;

    for (i = 0; i < nverts; i++) {
        if (verts[i].used) {
            verts[i].Pos[3] = 1.0f;
            MulVec4Mat4(verts[i].Pos, xpos, ((MBV_WINDOW *)g->cwin_p)->world_screen);
            if (!(xpos[3] <= 0.0)) {
                invw = 1.0 / xpos[3];
                x = (unsigned int)(xpos[0] * invw * 16.0);
                y = (unsigned int)(xpos[1] * invw * 16.0);
                if (x < 0x10000 && y < 0x10000) {
                    verts[i].x = x;
                    verts[i].y = y;
                    verts[i].z = (unsigned int)(xpos[2] * invw);
                    continue;
                }
            }
            verts[i].z = 0;
        }
    }
}

extern "C" void MBPolyInstUpdateTex(polyinst *poly, int texidx)
{
    PolyVert *pverts = poly->verts;
    int n = poly->nverts;
    ROMTEX *tex;
    int i;

    if (texidx >= 0) {
        poly->texidx = texidx;
        tex = MBGetRomTexture(texidx);
        for (i = 0; i < n; i++) {
            pverts[i].s = stvals[n - 3][i][0] * (double)tex->Width * 16.0 + 0.5;
            pverts[i].t = stvals[n - 3][i][1] * (double)tex->Height * 16.0 + 0.5;
        }
    } else {
        poly->texidx = -1;
        for (i = 0; i < n; i++) {
            pverts[i].s = 0;
            pverts[i].t = 0;
        }
    }
}

extern "C" void MBPolyInstUpdateVerts(polyinst *poly, int nverts, float (*xyz)[3])
{
    PolyVert *v = poly->verts;
    int i;

    poly->nverts = nverts;
    if (xyz) {
        for (i = 0; i < nverts; i++) {
            v[i].Pos[0] = xyz[i][0];
            v[i].Pos[1] = xyz[i][1];
            v[i].Pos[2] = xyz[i][2];
            v[i].used = 1;
        }
    }
}

extern "C" void MBPolyInstSetColorAlpha(polyinst *poly, unsigned int color, int alpha)
{
    if (alpha < 0)
        alpha = poly->argb >> 24;
    poly->argb = (unsigned int)((0xff - alpha) >> 1) << 24 | color;
}

extern "C" void MBRemovePolyInst(polyinst *poly)
{
    PolyVert *v = poly->verts;
    int i;

    for (i = 0; i < 4; i++)
        v[i].used = 0;
    poly->nverts = 0;
    if (poly->prev) {
        poly->prev->next = poly->next;
        if (poly->next)
            poly->next->prev = poly->prev;
    } else {
        poly->header->polys = poly->next;
        if (poly->next)
            poly->next->prev = 0;
    }
    poly->next = 0;
}

extern "C" polyinst *MBNewPoly(struct mbnode *node, int nverts, int texidx, float (*xyz)[3])
{
    polyheader *ph;
    polyinst *poly;
    polyinst *p;
    int i;

    if (nverts < 3 || nverts > 4)
        return 0;
    if (!node)
        node = MBPolyDefaultNode;
    ph = (polyheader *)node->data.p;
    for (i = 0; i < NumPolyInsts; i++)
        if (PolyInstanceList[i].nverts <= 0)
            break;
    if (i >= 0x80) {
        AudioEndGame(lbl_0012E0E0);
        return 0;
    }
    if (i == NumPolyInsts)
        NumPolyInsts++;
    PolyInstanceList[NumPolyInsts].nverts = -1;
    poly = &PolyInstanceList[i];
    if (!poly->verts && ph->numverts + 4 > ph->maxverts) {
        AudioEndGame(lbl_0012E0F8);
        return 0;
    }
    poly->hide = 0;
    poly->texidx = -1;
    poly->argb = 0x80ffffff;
    poly->zmod = 0;
    poly->dzmod = 0;
    if (!poly->verts) {
        poly->vertidx = ph->numverts;
        poly->verts = &ph->vertlist[poly->vertidx];
        ph->numverts += 4;
    }
    for (i = 0; i < 4; i++) {
        poly->verts[i].Pos[0] = 0;
        poly->verts[i].Pos[1] = 0;
        poly->verts[i].Pos[2] = 0;
        poly->verts[i].used = 0;
    }
    p = ph->polys;
    if (p) {
        while (p->next)
            p = p->next;
        p->next = poly;
        poly->prev = p;
    } else {
        ph->polys = poly;
        poly->prev = 0;
    }
    poly->next = 0;
    poly->header = ph;
    MBPolyInstUpdateVerts(poly, nverts, xyz);
    MBPolyInstUpdateTex(poly, texidx);
    return poly;
}

extern "C" polyheader *MBCreatePolyHeader(int maxverts)
{
    polyheader *ph;

    if (NumPolyHeaders >= 0x10) {
        AudioEndGame(lbl_0012E118);
        return 0;
    }
    ph = &PolyHeaderList[NumPolyHeaders++];
    ph->vertlist = &PolyVertPool[NumPolyVerts];
    ph->polys = 0;
    ph->maxverts = maxverts;
    ph->numverts = 0;
    NumPolyVerts += maxverts;
    return ph;
}

// Not kept by the retail link: MBInitPolys has it inline.
static struct mbnode *MBNewPolyNode(struct mbnode *parent, int maxverts, int polytype)
{
    struct mbnode *node = MBNewNode(parent, unitmat, 10);

    if (node) {
        void *ph = MBCreatePolyHeader(maxverts);
        node->flags = polytype;
        node->data.p = ph;
        node->index = 0;
    }
    return node;
}

extern "C" void *memset(void *dst, int c, unsigned int n);
#pragma intrinsic(memset)

extern "C" void MBInitPolys(int create)
{
    memset(PolyInstanceList, 0, sizeof(PolyInstanceList));
    PolyInstanceList[0].nverts = -1;
    NumPolyInsts = 0;
    NumPolyHeaders = 0;
    NumPolyVerts = 0;
    if (create) {
        MBPolyDefaultNode = MBNewPolyNode(0, 0x100, 0);
        MBPolyDefaultNode->flags |= 4;
    } else {
        MBPolyDefaultNode = 0;
    }
}
