/* code\mb\pb_error.c, the file's tail: bulletproof_printf.
 * Non-matching (config/xbox/nonmatching.txt): the logic and layout match,
 * but our compiler factors the glyph index as x + 2 * (row * 128 + col)
 * where retail adds (x + row * 256) + col * 2, schedules the first memset
 * test differently and picks other scratch registers for two lea's. */
#include "mb/pb_modules.h"
#include "shared/fakelib.h"

typedef struct sceGsLoadImage {
    unsigned __int64 q[12];
} sceGsLoadImage;

typedef struct tGS_DISPFB2 {
    unsigned int FBP : 9;
    unsigned int FBW : 6;
    unsigned int PSM : 5;
    unsigned int p0 : 12;
    unsigned int DBX : 11;
    unsigned int DBY : 11;
    unsigned int p1 : 10;
} tGS_DISPFB2;

typedef struct tGS_BGCOLOR {
    unsigned int R : 8;
    unsigned int G : 8;
    unsigned int B : 8;
    unsigned int p0 : 8;
    unsigned int p1;
} tGS_BGCOLOR;

typedef struct sceGsDispEnv {
    unsigned __int64 pmode;            /* 0x00 tGS_PMODE */
    unsigned __int64 smode2;           /* 0x08 tGS_SMODE2 */
    tGS_DISPFB2 dispfb;                /* 0x10 */
    unsigned __int64 display;          /* 0x18 tGS_DISPLAY2 */
    tGS_BGCOLOR bgcolor;               /* 0x20 */
} sceGsDispEnv;

extern sceGsDispEnv dispenv;
/* 5x7 glyphs for '!' to 'Z', one byte per pixel. */
extern unsigned char ramfont[][35];
/* bp_error_rgb, bulletproof_printf's background colour, 0xRRGGBB; left
 * unnamed while ml_error.c, ml_mem.c, atree.c and main.c use the label. */
extern unsigned int lbl_0012ED1C;
extern char pb_error_where_bp[];

void *memset(void *dst, int c, unsigned int n);
#pragma intrinsic(memset)

int pbGsSyncPath(int no_block, int timeout, char *from);
void fb_all_clear(void);

void bulletproof_printf(char *msg)
{
    sceGsLoadImage pTex;
    int scrn_yp;
    int My_texture1[0x800];
    int x, row, col;
    char c;
    unsigned char *glyph;

    sceGsResetPath();
    sceGsResetGraph(0, 0, 2, 1);
    fb_all_clear();
    ((void (*)(sceGsDispEnv *, short, unsigned short, short, short, short))AudioEndGame)(&dispenv, 0, video_width, video_height / 2, 0, 0);
    dispenv.bgcolor.R = (lbl_0012ED1C >> 17) & 0x7f;
    dispenv.bgcolor.G = (lbl_0012ED1C >> 9) & 0x7f;
    dispenv.bgcolor.B = (lbl_0012ED1C >> 1) & 0x7f;
    dispenv.dispfb.FBP = 0;
    FlushCache(0);
    sceGsPutDispEnv(&dispenv);
    VSync();
    sceGsPutDispEnv(&dispenv);
    fb_all_clear();

    scrn_yp = 50;
    while (*msg) {
        memset(My_texture1, 0, sizeof(My_texture1));
        for (x = 0; *msg; x += 12, msg++) {
            if (x >= 0xfc)
                break;
            c = *msg;
            if (c >= 'a' && c <= 'z')
                c -= 'a' - 'A';
            if (c == '\\')
                c = '%';
            else if (c == '[')
                c = '(';
            else if (c == ']')
                c = ')';
            else if (c < '!' || c > 'Z')
                c = '.';
            if (c != ' ') {
                glyph = ramfont[c - '!'];
                for (row = 0; row < 7; row++) {
                    for (col = 0; col < 5; col++) {
                        if (*glyph) {
                            My_texture1[row * 256 + x + col * 2] = 0xffffff;
                            My_texture1[row * 256 + x + col * 2 + 1] = 0xffffff;
                        }
                        glyph++;
                    }
                }
            }
        }
        sceGsSetDefLoadImage(&pTex, 0, 10, 0, 50, scrn_yp, 256, 8);
        FlushCache(0);
        sceGsExecLoadImage(&pTex, My_texture1);
        pbGsSyncPath(0, 0, pb_error_where_bp);
        scrn_yp += 12;
    }
}
