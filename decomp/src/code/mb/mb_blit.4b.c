/* code\mb\mb_blit.cpp, MBBlitSetTex (between MBBlitSetCrop and MBBlitGetTex).
 * extern "C" in the original; written as C so the C-only builds get it. */
#include "shared/mb_node.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"

/* Called with the texture index only in this file. */
ROMTEX *MBGetRomTexture(unsigned int texidx);

int MBBlitSetTex(struct blitinst *blit, int texidx, int texadd)
{
    int old = blit->tex_idx;
    int sw = 0, sh = 0;
    int oldw, oldh, w, h;
    ROMTEX *rt;
    float f;

    if (texidx < 0)
        texidx = old;
    texidx += texadd;
    blit->tex_idx = texidx;
    if (texidx == old)
        return old;
    if (blit->flags & 0x400)
        sw = -1;
    if (blit->flags & 0x800)
        sh = -1;
    if (sw == -1 || sh == -1)
        MBBlitSetSize(blit, sw, sh);
    if (old >= 0) {
        rt = MBGetRomTexture(old);
        oldw = rt->Width;
        oldh = rt->Height;
    } else {
        oldw = 1;
        oldh = 1;
    }
    rt = MBGetRomTexture(texidx);
    w = rt->Width;
    h = rt->Height;
    if (oldw != w) {
        f = (float)w / oldw;
        blit->s_left = blit->s_left * f + 0.5;
        blit->s_right = blit->s_right * f + 0.5;
    }
    if (oldh != h) {
        f = (float)h / oldh;
        blit->t_top = blit->t_top * f + 0.5;
        blit->t_bot = blit->t_bot * f + 0.5;
    }
    return old;
}
