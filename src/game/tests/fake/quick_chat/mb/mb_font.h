/* For tests without the decomp: what src/game's quick_chat.c reads of the
 * game's fonts. The game's own header is the decomp's include/mb/mb_font.h. */
#ifndef FAKE_MB_FONT_H
#define FAKE_MB_FONT_H

struct blitinst;

struct blitinst_letter {
    unsigned int flags;
    unsigned int tex_idx;
    unsigned short x, y;
    unsigned int z;
    unsigned short width, height;
    unsigned short s_left, s_right, t_top, t_bot;
    unsigned int argb[1];
    unsigned short blitw, blith;
};

struct Font {
    int Height;
    struct blitinst_letter *Letters;
    int NLetters;
    int Flags;
};

extern int mbfont_space[0x23];
extern int font_count;
extern struct Font *fonts[0x23];

#endif
