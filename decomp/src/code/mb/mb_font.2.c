/* code\mb\mb_font.c, MBSetFontScale, MBSetFontScaleSpace */

#include "mb/mb_font.h"

/* MBSetFontAlpha (parked) follows this run; its draft is under
 * MB_FONT_DRAFTS, which mb_font.2b.c defines. */

void MBSetFontScale(float scale_x, float scale_y)
{
    if (scale_x > 0.0f) {
        scaleX = scale_x;
        scaleX_sp = scale_x;
    }
    if (scale_y > 0.0f) {
        scaleY = scale_y;
        scaleY_sp = scale_y;
    }
}

void MBSetFontScaleSpace(float scale_x, float scale_y)
{
    if (scale_x > 0.0f)
        scaleX_sp = scale_x;
    if (scale_y > 0.0f)
        scaleY_sp = scale_y;
}

#ifdef MB_FONT_DRAFTS
unsigned int MBSetFontAlpha(unsigned int alpha)
{
    unsigned int old = 0x100 - (((unsigned char *)&fontColor)[3] << 1);

    fontColor &= 0xffffff;
    fontColor |= (0x80 - (alpha >> 1)) << 24;
    return old;
}
#endif
