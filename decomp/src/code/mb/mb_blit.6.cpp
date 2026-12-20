// code\mb\mb_blit.cpp, the file's tail: MBDrawBlits and MBNewBlit, with the
// object's .data and .bss. MBOX_NewBlit to MBBlitSetFlags are C in mb_blit.9.c.
extern "C" {
#include "shared/gdl_static.h"
#include "shared/mb_node.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"
}

struct tempquad { unsigned int w[9]; };

extern "C" {
double floor(double x);
void pbSPFreeAll(void);
void pbResetDORegs(void);
void DrawBlit(blitinst *blit);
void DrawBlitFlatQuad(blitinst *blit);
blitinst *MBCreateBlit(void);
void MBBlitSetPos(blitinst *blit, int x, int y, float z);
void MBBlitGetPos(blitinst *blit, int *xp, int *yp, float *zp);
void MBBlitGetSize(blitinst *blit, int *wp, int *hp);

extern unsigned int vb_counter;
}

// <math.h>'s C++ floorf (static here so no copy is emitted).
static inline float floorf(float _X)
{
    return (float)floor((double)_X);
}

extern "C" {
extern int MboxCounts[12];
}

// mb_blit.obj's .bss, in the PDB's order. The HILITE_ values are file
// statics, kept static so cl knows the stores alias nothing (MBDrawBlits
// loads the blit list ahead of the HILITE_FRAC store); statics.txt exports
// them for the asm. k2PI stays external for its asm users. In extern "C"
// as mb_blit_draw.cpp declares them: a C++ global's name is mangled under
// cl, so the other unit's C name would miss it.
extern "C" {
GDL_STATIC float HILITE_END = 0;
tempquad TempQuadList[0x100] = {0};
int DidTempQuads = 0;
int NumTempQuads = 0;
int NumTempBlits = 0;
int NumBlitInsts = 0;
GDL_STATIC float HILITE_END_INV = 0;
blitinst TempBlitList[0x20] = {0};
int DidTempBlits = 0;
GDL_STATIC float HILITE_FRAC = 0;
blitinst BlitInstanceList[0x180] = {0};
struct mbnode *MBBlitDefaultNode = 0;
struct mbnode *MBBlitLastNode = 0;
struct mbnode *MBBlitFirstNode = 0;
int MBKeepTempBlits = 0;
float k2PI = 0;
}

// mb_blit.obj's .data. HILITE_FRAMES and the two register shadows are file
// statics in the PDB; blit_lastflags and blit_lastzflags stay static so cl
// schedules MBDrawBlits' stores as the original does, and cc.py exports them
// for the other units (config/xbox/statics.txt). The strings are 4-aligned.
extern "C" {
float lbl_0012CA14 = 150.0f;    // HILITE_FRAMES
unsigned int lbl_0012CA18 = -1; // blit_lasttex
GDL_STATIC int blit_lastflags = -1;
GDL_STATIC int blit_lastzflags = -1;
char lbl_0012CA24[0x1C] = "DRAWBLIT COULD NOT LOAD TEX";
char lbl_0012CA40[0x20] = "Attempt to add too many blits";
char lbl_0012CA60[0x2C] = "Attempt to order blits in different nodes";
char lbl_0012CA8C[0x10] = "Too Many Quads";
char lbl_0012CA9C[0x14] = "Too Many Temp Blits";
}

// pbBlitNewPage, inlined here as in the original.
static __forceinline void BlitNewPage(void)
{
    lbl_0012CA18 = -1;
    blit_lastflags = -1;
    blit_lastzflags = -1;
}

extern "C" int MBDrawBlits(struct mbnode *node)
{
    PBGLOBAL *pbg_p = pbg;
    blitinst *blit;
    float vc;
    int i;

    if (node->data.p || node == MBBlitLastNode) {
        BlitNewPage();
        HILITE_END = pbg_p->blit_p->screen_height + pbg_p->blit_p->screen_width;
        HILITE_END_INV = 1.0 / HILITE_END;
        vc = vb_counter;
        HILITE_FRAC = (vc - floorf(vc / lbl_0012CA14) * lbl_0012CA14) / lbl_0012CA14;
        for (blit = (blitinst *)node->data.p; blit; blit = blit->next) {
            if (!(blit->flags & 1)) {
                MboxCounts[10]++;
                DrawBlit(blit);
            }
        }
        if (node == MBBlitLastNode) {
            for (i = 0; i < NumTempQuads; i++)
                DrawBlitFlatQuad((blitinst *)&TempQuadList[i]);
            DidTempQuads = 1;
        }
        if (node == MBBlitLastNode) {
            for (i = 0; i < NumTempBlits; i++)
                DrawBlit(&TempBlitList[i]);
            DidTempBlits = 1;
        }
        lbl_0012CA18 = -1;
        blit_lastflags = -1;
        blit_lastzflags = -1;
        pbSPFreeAll();
        pbResetDORegs();
    }
    return 0;
}

extern "C" blitinst *MBNewBlit(struct mbnode *node, int texidx, int x, int y, int width, int height)
{
    blitinst *blit, *b;

    if (!node)
        node = MBBlitDefaultNode;
    blit = MBCreateBlit();
    if (!blit)
        return 0;
    b = (blitinst *)node->data.p;
    if (b) {
        while (b->next)
            b = b->next;
        b->next = blit;
        blit->prev = b;
    } else {
        node->data.p = blit;
        blit->prev = 0;
    }
    blit->node = node;
    MBBlitSetTex(blit, texidx, 0);
    MBBlitSetPos(blit, x, y, 1.0f);
    MBBlitSetSize(blit, width, height);
    MBBlitSetCrop(blit, 0.0f, 1.0f, 0.0f, 1.0f);
    return blit;
}
