/* code\mb\mb_font.c, MBResetFontData to MBFontUpdateWindow */

#include "mb/mb_font.h"

void *memset(void *dst, int c, unsigned int n);
#pragma intrinsic(memset)

/* MBNewFont follows this run, in mb_font.1b.c. */

/* The font state reset that MBResetFontData, MBResetFonts and MBInitFonts
   share (inlined into each). */
static __forceinline void ResetFonts(void)
{
    message_count = 0;
    textbuf_count = 0;
    current_font_index = -1;
    scaleY = 1.0f;
    scaleX = 1.0f;
    scaleY_sp = 1.0f;
    scaleX_sp = 1.0f;
    fontFlags = 0;
    fontZ = 0.25f;
    fontColor = 0x80808080;
}

void MBResetFontData(void)
{
    ResetFonts();
    message_lock_level = -1;
}

void MBResetUnlockedFonts(int level)
{
    if (font_count != lock_font_count[level]) {
        font_count = lock_font_count[level];
        fonts_just_removed = 1;
    }
    MBResetFontData();
}

void MBLockFonts(int level)
{
    lock_font_count[level] = font_count;
}

void MBResetFonts(void)
{
    ResetFonts();
}

void MBHideMarkedMessages(void)
{
    int i;

    for (i = 0; i < message_count; i++) {
        if (messages[i].Flags & 0x2000000)
            messages[i].Flags |= 1;
    }
}

void MBInitFonts(void)
{
    font_count = 0;
    fonts_just_removed = 1;
    memset(lock_font_count, 0, sizeof(lock_font_count));
    ResetFonts();
}

void MBFontUpdateWindow(float scalex, float scaley)
{
    int f;
    int i;
    struct Font *font;
    struct blitinst_letter *b;
    unsigned int flags;
    unsigned short width;

    for (f = 0; f < font_count; f++) {
        font = fonts[f];
        for (i = 0; i < font->NLetters; i++) {
            b = &font->Letters[i];
            width = b->width;
            if (width == 0)
                continue;
            flags = b->flags;
            if (flags & 0x40)
                continue;
            b->x = b->x * scalex;
            b->y = b->y * scaley;
            b->width = width * scalex;
            if (!(flags & 0x100))
                b->height = b->height * scaley;
        }
    }
}

