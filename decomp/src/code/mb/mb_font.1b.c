/* code\mb\mb_font.c, MBNewFont (0x95050-0x952B0). The letter count wants its own
 * pointer walk and the letter table's memset after NLetters (matching mb_font-01). */

#include "mb/mb_font.h"

#include <string.h>
#pragma intrinsic(memset)

extern char lbl_0012CAB8[];     /* "MBNewFont: MBNewBlit failed" */
extern char lbl_0012CAD4[];     /* "Too many fonts" */

int MBNewFont(struct FontInfo *font_info, int space, int font_max, int blit_max)
{
    struct Font *font;
    struct TEXDEF *tex = 0;
    float invheight;
    float invwidth;
    int i;
    int n;
    struct blitinst *blit;
    struct FontLetter *fl;
    struct blitinst_letter *b;

    invwidth = 0.125f;
    invheight = 0.125f;
    i = MBOX_FindTexture_Err(font_info->Name, &tex, 1);
    blit = MBNewBlit(0, i, 0, 0, -1, -1);
    if (!blit)
        FatalErrorC(lbl_0012CAB8, 0x800000);
    if (tex) {
        invwidth = 1.0 / tex->Width;
        invheight = 1.0 / tex->Height;
    }
    n = 0;
    fl = font_info->Letters;
    for (i = 0; i < font_max && fl->Letter; i++, fl++) {
        if (fl->Letter > n)
            n = fl->Letter;
    }
    n++;
    font = (struct Font *)AllocMem(sizeof(struct Font));
    memset(font, 0, sizeof(struct Font));
    font->Letters = (struct blitinst_letter *)AllocMem(n * sizeof(struct blitinst_letter));
    font->NLetters = n;
    memset(font->Letters, 0, n * sizeof(struct blitinst_letter));
    if (font_info->Height & 0x100)
        font->Flags |= 1;
    font->Height = font_info->Height & 0xff;
    fl = font_info->Letters;
    for (i = 0; i < font_max && fl->Letter; i++, fl++) {
        b = &font->Letters[fl->Letter];
        *b = *(struct blitinst_letter *)blit;
        MBBlitSetTex((struct blitinst *)b, -1, i / blit_max);
        MBBlitSetSize((struct blitinst *)b, fl->Width, font->Height);
        b->blitw = fl->Width;
        b->blith = font->Height;
        MBBlitSetCrop((struct blitinst *)b, fl->X * invwidth, (fl->Width + fl->X) * invwidth,
                      fl->Y * invheight, (font->Height + fl->Y) * invheight);
    }
    MBRemoveBlit(blit);
    if (current_font_index < 0)
        current_font_index = font_count;
    fonts[font_count] = font;
    mbfont_space[font_count] = space;
    font_count++;
    if (font_count >= 0x23)
        FatalErrorC(lbl_0012CAD4, 0x800000);
    return font_count - 1;
}
