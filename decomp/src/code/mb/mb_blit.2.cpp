// code\mb\mb_blit.cpp, second run: MBEndBlits to MBRemoveBlit.
extern "C" {
#include "shared/mb_node.h"
#include "mb/mb_font.h"
}

extern "C" {
void pbSPFreeAll(void);
void pbResetDORegs(void);
void FatalErrorC(const char *str, unsigned int color);

extern int MBKeepTempBlits;
extern int DidTempBlits;
extern int DidTempQuads;
extern int NumTempQuads;
extern int NumTempBlits;
extern int NumBlitInsts;
extern blitinst BlitInstanceList[0x180];
extern blitinst TempBlitList[];

extern unsigned int lbl_0012CA18;
extern int blit_lastflags;     // mb_blit.6.cpp's statics (statics.txt)
extern int blit_lastzflags;
extern char lbl_0012CA40[];
}

extern "C" void MBEndBlits(void)
{
    lbl_0012CA18 = -1;
    blit_lastflags = -1;
    blit_lastzflags = -1;
    pbSPFreeAll();
    pbResetDORegs();
}

extern "C" void MBResetBlits(void)
{
    DidTempBlits = 0;
    DidTempQuads = 0;
    if (!MBKeepTempBlits) {
        NumTempQuads = 0;
        NumTempBlits = 0;
    }
}

static void MBBlitUpdateWindowSub(blitinst *blit, float scalex, float scaley)
{
    unsigned int flags = blit->flags;

    if (!(flags & 0x42)) {
        blit->x = blit->x * scalex + 0.5;
        blit->y = blit->y * scaley + 0.5;
        blit->width = blit->width * scalex + 0.5;
        if (!(flags & 0x100))
            blit->height = blit->height * scaley + 0.5;
    }
}

extern "C" void MBBlitUpdateWindow(float scalex, float scaley)
{
    int i;

    for (i = 0; i < NumBlitInsts; i++)
        MBBlitUpdateWindowSub(&BlitInstanceList[i], scalex, scaley);
    for (i = 0; i < NumTempBlits; i++)
        MBBlitUpdateWindowSub(&TempBlitList[i], scalex, scaley);
}

// A static of the file; global here so the asm callers after corner_hilite
// and the parked functions reach it (symbols_manual.txt).
extern "C" blitinst *MBCreateBlit(void)
{
    blitinst *blit;
    int i;

    for (i = 0; i < NumBlitInsts; i++)
        if (BlitInstanceList[i].flags & 2)
            break;
    if (i >= 0x17f) {
        FatalErrorC(lbl_0012CA40, 0x800000);
        return 0;
    }
    if (i >= NumBlitInsts)
        NumBlitInsts++;
    blit = &BlitInstanceList[i];
    blit->flags = 0;
    blit->prev = 0;
    blit->next = 0;
    blit->tex_idx = -1;
    blit->argb[0] = 0x80808080;
    blit->argb[1] = 0x80808080;
    blit->argb[2] = 0x80808080;
    blit->argb[3] = 0x80808080;
    return blit;
}

extern "C" blitinst *MBRemoveBlit(blitinst *blit)
{
    if (blit && blit->node) {
        blit->flags = 2;
        if (blit->prev) {
            blit->prev->next = blit->next;
            if (blit->next)
                blit->next->prev = blit->prev;
        } else {
            blit->node->data.p = blit->next;
            if (blit->next)
                blit->next->prev = 0;
        }
        blit->next = 0;
    }
    return 0;
}
