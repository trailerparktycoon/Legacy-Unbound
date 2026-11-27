/* Types and data of code\mb\mb_font.c (layouts from shell3D.pdb). */
#ifndef MB_MB_FONT_H
#define MB_MB_FONT_H

#include "mb/ml_lane.h"
#include "shared/mb_model.h"

struct mbnode;

typedef struct blitinst {
    unsigned int flags;             /* 0x00 */
    unsigned int tex_idx;           /* 0x04 */
    short x;                        /* 0x08 */
    short y;                        /* 0x0A */
    unsigned int z;                 /* 0x0C */
    unsigned short width;           /* 0x10 */
    unsigned short height;          /* 0x12 */
    unsigned short s_left;          /* 0x14 */
    unsigned short s_right;         /* 0x16 */
    unsigned short t_top;           /* 0x18 */
    unsigned short t_bot;           /* 0x1A */
    unsigned int argb[4];           /* 0x1C */
    struct blitinst *prev;          /* 0x2C */
    struct blitinst *next;          /* 0x30 */
    struct mbnode *node;            /* 0x34 */
} blitinst;

typedef struct blitinst_letter {
    unsigned int flags;             /* 0x00 */
    unsigned int tex_idx;           /* 0x04 */
    unsigned short x;               /* 0x08 */
    unsigned short y;               /* 0x0A */
    unsigned int z;                 /* 0x0C */
    unsigned short width;           /* 0x10 */
    unsigned short height;          /* 0x12 */
    unsigned short s_left;          /* 0x14 */
    unsigned short s_right;         /* 0x16 */
    unsigned short t_top;           /* 0x18 */
    unsigned short t_bot;           /* 0x1A */
    unsigned int argb[1];           /* 0x1C */
    unsigned short blitw;           /* 0x20 */
    unsigned short blith;           /* 0x22 */
} blitinst_letter;

struct FontLetter {
    int Letter;
    int Width;
    int X;
    int Y;
};

/* game/btext.h's FontInfo: on 64-bit builds a host struct that
 * font_init_desc fills from the font file (the file keeps its 0xC-byte
 * 32-bit layout). */
struct FontInfo {
    char *Name;
    int Height;
    struct FontLetter *Letters;
};

struct Font {
    int Height;
    struct blitinst_letter *Letters;
    int NLetters;
    int Flags;
};

struct FontMessage {
    unsigned int Flags;             /* 0x00 */
    int X;                          /* 0x04 */
    int Y;                          /* 0x08 */
    float Z;                        /* 0x0C */
    char *String;                   /* 0x10 */
    float ScaleX;                   /* 0x14 */
    float ScaleX_sp;                /* 0x18 */
    float ScaleY;                   /* 0x1C */
    float ScaleY_sp;                /* 0x20 */
    short Font;                     /* 0x24 */
    short AltTex;                   /* 0x26 */
    unsigned int argb;              /* 0x28 */
};

struct blitinst *MBNewBlit(struct mbnode *node, int texidx, int x, int y,
                           int width, int height);
int MBBlitSetTex(struct blitinst *blit, int texidx, int texadd);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetCrop(struct blitinst *blit, float left, float right, float top,
                   float bot);
void MBBlitGetSize(struct blitinst *blit, int *wp, int *hp);
struct blitinst *MBRemoveBlit(struct blitinst *blit);
void pbBlitNewPage(void);
int MBOX_FindTexture_Err(char *name, struct TEXDEF **tex, int err);
void *AllocMem(int amount);
int MBFontStringWidth(char *ss);

/* File statics of mb_font.c, defined in src/bss/code/mb/mb_font.c. */
extern int message_count;
extern int mbfont_space[0x23];
extern int save_textbuf_count;
extern int font_count;
extern int current_font_index;
extern int save_message_count;
extern int lock_textbuf_count[0x8];
extern int textbuf_count;
extern int lock_message_count[0x8];
extern int lock_font_count[0x8];
extern char textbuf_001419D0[0x1000];
#define textbuf textbuf_001419D0
extern struct FontMessage messages[0x1F4];
extern int fonts_just_removed;

/* Globals of mb_font.c, unnamed in symbols.txt (PDB order, fonts at the
   address MBNewFont stores to). */
#define fonts lbl_00BA7E60
#define scaleX_sp lbl_00BA7EEC
#define fontZ lbl_00BA7EF0
#define scaleX lbl_00BA7EF4
#define scaleY_sp lbl_00BA7EF8
#define scaleY lbl_00BA7EFC
#define fontColor lbl_00BA7F00
#define fontFlags lbl_00BA7F04
extern struct Font *lbl_00BA7E60[0x23];
extern float lbl_00BA7EEC;
extern float lbl_00BA7EF0;
extern float lbl_00BA7EF4;
extern float lbl_00BA7EF8;
extern float lbl_00BA7EFC;
extern unsigned int lbl_00BA7F00;
extern unsigned int lbl_00BA7F04;

/* message_lock_level, a file static initialised to -1 in .data. */
#define message_lock_level lbl_0012CAB4
extern int lbl_0012CAB4;

#endif
