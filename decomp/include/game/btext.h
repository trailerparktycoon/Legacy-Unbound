/* code\game\btext.c: fonts and the string tables (types from shell3D.pdb). */
#ifndef GAME_BTEXT_H
#define GAME_BTEXT_H

#include "shared/gdl_int.h"

struct FontLetter;

/* A font description file ("fonts/<name>.fnt") is this struct, 0xC bytes,
 * then its letter table. Name and Letters are slots font_init_desc fills;
 * on the 32-bit builds the file is used in place, as the original does. A
 * 64-bit FontInfo is 0x18 bytes and doesn't fit the file, so there each
 * font gets a host FontInfo (btext.c) with Height from the file's 0x04 and
 * Letters at its 0x0C, and the file stays as it is. */
struct FontInfo {
    char *Name;                  /* 0x00 */
    int Height;                  /* 0x04 */
    struct FontLetter *Letters;  /* 0x08 */
}; /* 0xC */

#define FONTFILE_HEIGHT 0x04     /* the file's Height */
#define FONTFILE_LETTERS 0x0C    /* the file's letter table */

typedef char fontinfo_size_check[(!GDL_PTR32 || sizeof(struct FontInfo) == 0xC) ? 1 : -1];

struct WADentry;

struct WAD {
    unsigned int *base;          /* 0x00 */
    unsigned int TOCentries;     /* 0x04 */
    struct WADentry *TOC;        /* 0x08 */
}; /* 0xC */

struct STRINGFONT {
    char desc[16];               /* 0x00 */
    int fontid;                  /* 0x10 */
}; /* 0x14 */

struct STRINGMSG {
    int num;                     /* 0x00 */
    int first;                   /* 0x04 */
    int font;                    /* 0x08 */
    float scale;                 /* 0x0C */
    float sscale;                /* 0x10 */
}; /* 0x14 */

struct STRINGLIST {
    int num;                     /* 0x00 */
    int first;                   /* 0x04 */
}; /* 0x8 */

struct STRINGINFO {
    struct WAD Wad;              /* 0x00 */
    struct STRINGFONT *Fonts;    /* 0x0C */
    char *Text;                  /* 0x10 */
    int *TextOff;                /* 0x14 */
    struct STRINGMSG *Messages;  /* 0x18 */
    int *ListOff;                /* 0x1C */
    struct STRINGLIST *Lists;    /* 0x20 */
    char *Defs;                  /* 0x24 */
    int *MsgDefOff;              /* 0x28 */
    int *ListDefOff;             /* 0x2C */
    int NFonts;                  /* 0x30 */
    int NMessages;               /* 0x34 */
    int NLists;                  /* 0x38 */
    int NMsgDefs;                /* 0x3C */
    int NListDefs;               /* 0x40 */
}; /* 0x44 */

/* Communal string tables (PDB 0xC5CC40 and 0xC5CCA0, at language's delta). */
extern struct STRINGINFO GameText;
extern struct STRINGINFO ScrollText[2];

/* The file's .bss. */
extern int shadow_color;
extern struct FontInfo *font_info[14];
extern int stringtext_y;
extern int stringtext_dy;
extern int hilite_tex;

/* Strings in .data: "%s.fnt", "fonts". */
extern char lbl_00119028[];
extern char lbl_00119030[];

/* code\mb font calls. */
void MBInitFonts(void);
void MBNewFont(struct FontInfo *font_info, int space, int font_max, int blit_max);
int MBSetFont(int index);
void MBSetFontScale(float scale_x, float scale_y);
int MBFontStringWidth(char *ss);
int MBFontHeight(int fontidx);
void *AllocFile(const char *dir, const char *name);

int FixMLineText(char *instr, char *outstr, char **strp);
int TextMLines(char *instr);
int FontStringWidth(char *s, int font, float scale);
int FontHeight(int font, float scale);
int TextHeightMLines(int font, float scale, char *str);
char *GetStringText(int msg, int idx, int *font);

#endif
