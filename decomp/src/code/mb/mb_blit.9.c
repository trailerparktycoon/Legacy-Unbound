/* code\mb\mb_blit.cpp, the last run: MBOX_NewBlit to MBBlitSetFlags. These are
 * extern "C" in the original and compile the same as C, so the C-only builds
 * get them; the object's data stays with mb_blit.6.cpp. */
#include "shared/mb_node.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"

void MBBlitSetPos(struct blitinst *blit, int x, int y, float z);
void MBBlitGetPos(struct blitinst *blit, int *xp, int *yp, float *zp);
void MBBlitGetSize(struct blitinst *blit, int *wp, int *hp);

/* mb_blit.obj's .data and .bss (mb_blit.6.cpp). */
extern int NumTempBlits;
extern struct blitinst TempBlitList[0x20];
extern char lbl_0012CA9C[0x14]; /* "Too Many Temp Blits" */

struct blitinst *MBOX_NewBlit(char *name, int x, int y)
{
    int texidx = MBOX_FindTexture_Err(name, 0, 1);

    return MBNewBlit(0, texidx, x, y, -1, -1);
}

struct blitinst *MBOX_NewBlitSized(char *name, int x, int y, int w, int h)
{
    int texidx = MBOX_FindTexture_Err(name, 0, 1);

    return MBNewBlit(0, texidx, x, y, w, h);
}

struct blitinst *MBNewTempBlit(int texidx, int x, int y, int w, int h)
{
    struct blitinst *blit;

    if (NumTempBlits >= 0x20)
        FatalErrorC(lbl_0012CA9C, 0x800000);
    NumTempBlits++;
    blit = &TempBlitList[NumTempBlits - 1];
    blit->flags = 0;
    blit->prev = 0;
    blit->next = 0;
    blit->tex_idx = -1;
    blit->argb[0] = 0x80808080;
    blit->argb[1] = 0x80808080;
    blit->argb[2] = 0x80808080;
    blit->argb[3] = 0x80808080;
    MBBlitSetTex(blit, texidx, 0);
    MBBlitSetPos(blit, x, y, 1.0f);
    MBBlitSetSize(blit, w, h);
    MBBlitSetCrop(blit, 0.0f, 1.0f, 0.0f, 1.0f);
    return blit;
}

unsigned int MBBlitSetFlags(struct blitinst *blit, unsigned int mask, unsigned int add)
{
    unsigned int old = blit->flags;
    unsigned int flags = (old & mask) | add;
    unsigned int changed = flags ^ old;
    unsigned short t;
    int x, y, w, h;

    if (changed) {
        if (changed & 0x140) {
            MBBlitGetPos(blit, &x, &y, 0);
            MBBlitGetSize(blit, &w, &h);
            blit->flags = flags;
            MBBlitSetPos(blit, x, y, -1.0f);
            MBBlitSetSize(blit, w, h);
        } else
            blit->flags = flags;
        if (changed & 0x20) {
            t = blit->s_left;
            blit->s_left = blit->s_right;
            blit->s_right = t;
        }
        if (changed & 0x80) {
            t = blit->t_top;
            blit->t_top = blit->t_bot;
            blit->t_bot = t;
        }
        blit->flags = flags;
    }
    return old;
}
