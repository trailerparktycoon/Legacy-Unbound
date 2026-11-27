/* code\mb\pb_error.c */
#include "mb/pb_modules.h"
#include "shared/fakelib.h"

/* PS2 GS image-transfer packet (giftag, BITBLTBUF, TRXPOS, TRXREG, TRXDIR
 * and their register addresses), 0x60 bytes. */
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
/* bulletproof_printf's background colour, 0xRRGGBB. */
extern unsigned int bp_error_rgb;
extern char pb_error_where_bp[];

/* Debug switches and this file's __FILE__ ":__LINE__" literals, in .data. */
extern int LFtest1;
extern int LFtest2;
extern char pb_error_where_fb[];
/* pbErrorDie's static local h, set from the debugger. */
extern volatile int pbErrorDie_h;

void *memset(void *dst, int c, unsigned int n);
#pragma intrinsic(memset)

int pbGsSyncPath(int no_block, int timeout, char *from);

void pbInitError(void)
{
    pbg->error_p = &pb_global_error;
}

void pbResetError(void)
{
    if (pbg->error_p == 0)
        pbg->error_p = &pb_global_error;
}

/* pbCloseError was folded by the retail link (/OPT:ICF); pbErrorf and
 * pbFatalErrorf are not in the retail image. */

void pbErrorDie(void)
{
    while (pbErrorDie_h == 0)
        ;
    switch (pbErrorDie_h) {
    case 2:
        break;
    case 3:
        Exit(0);
        break;
    default:
        pbErrorDie_h = 0;
        break;
    }
}

void fb_all_clear(void)
{
    sceGsLoadImage tp;
    unsigned int zero[0x400];
    unsigned int i;

    memset(zero, 0, sizeof(zero));
    FlushCache(0);
    for (i = 0; i < 0x1000; i++) {
        sceGsSetDefLoadImage(&tp, i << 4, 4, 0, 0, 0, 32, 32);
        if (LFtest1)
            FlushCache(0);
        sceGsExecLoadImage(&tp, zero);
        if (LFtest2)
            pbGsSyncPath(0, 0, pb_error_where_fb);
    }
}

/* bulletproof_printf follows in pb_error.2.c. */
