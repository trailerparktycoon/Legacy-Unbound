/* code\game\auxanim.c, a middle run: DoTexModSub (0x1AC60-0x1ACF0). It
 * matches with f declared first and the default case's sum read into
 * locals (cl then gives the DoTexScroll2Sub arguments eax and edx). */
#include "shared/mb_node.h"
#include "shared/mb_model.h"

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

extern unsigned int AFrame;

ROMTEX *MBGetRomTexture(int idx);
void MBSetRomTexture(int idx, ROMTEX *tex);
void DoTexScroll2Sub(struct texmod *texmod, int iframe, int idx, int V);

void DoTexModSub(struct texmod *texmod)
{
    int f;
    int texidx = texmod->texidx;
    int n;
    int src;
    int frame;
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
        src = texmod->sourceidx;
        frame = texmod->frame;
        MBSetRomTexture(texidx, MBGetRomTexture(src + frame));
        break;
    }
}
