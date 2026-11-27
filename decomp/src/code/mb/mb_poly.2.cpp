// code\mb\mb_poly.cpp, second run: MBDrawPolyInsts (DoPolyInstSub before it
// is not matched yet).
extern "C" {
#include "shared/mb_node.h"
#include "mb/mb_poly.h"
}

extern "C" {
void pbBlitNewPage(void);
void MBEndBlits(void);
void PolyXfrmVerts(PolyVert *verts, int nverts);
int DoPolyInstSub(polyinst *poly, int noregs);
}

// Not kept by the retail link: MBDrawPolyInsts has it inline.
static void DoPolyInst(polyinst *poly, int type, int border)
{
    if (poly->hide == 0 && poly->nverts >= 3) {
        if (border) {
            if (type == 0xb)
                DoPolyInstSub(poly, 0);
        } else {
            if (type == 0xb) {
                PolyTypeZMod += poly->dzmod;
                DoPolyInstSub(poly, 0);
            } else {
                DoPolyInstSub(poly, 0);
            }
        }
    }
}

extern "C" int MBDrawPolyInsts(struct mbnode *node)
{
    polyheader *ph = (polyheader *)node->data.p;
    polyinst *poly;

    if (ph->polys) {
        pbBlitNewPage();
        PolyXfrmVerts(ph->vertlist, ph->numverts);
        PolyTypeZMod = node->zmod;
        for (poly = ph->polys; poly; poly = poly->next)
            DoPolyInst(poly, node->type, 0);
        if (node->type == 0xb)
            for (poly = ph->polys; poly; poly = poly->next)
                DoPolyInst(poly, node->type, 1);
        MBEndBlits();
    }
    return 0;
}
