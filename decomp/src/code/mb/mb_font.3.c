/* code\mb\mb_font.c, MBSetFontFlags to MBSetFont */

#include "mb/mb_font.h"

unsigned int MBSetFontFlags(unsigned int flags)
{
    unsigned int old = fontFlags;

    fontFlags = flags;
    return old;
}

float MBSetFontZ(float z)
{
    float old = fontZ;

    fontZ = z;
    return old;
}

unsigned int MBSetFontColor(unsigned int color)
{
    unsigned int old = fontColor & 0xffffff;

    fontColor = (((color >> 1) & 0x7f7f7f) + 0x10101) | (fontColor & 0xff000000);
    return old;
}

int MBSetFont(int index)
{
    int old = current_font_index;

    current_font_index = index;
    return old;
}
