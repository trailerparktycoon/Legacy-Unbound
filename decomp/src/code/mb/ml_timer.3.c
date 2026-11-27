/* code\mb\ml_timer.c, third run: timer_print (a static of the file, global here so TimerPrint links to it) */

#include "mb/ml_timer.h"

/* The timer display mode: a global of another file, unnamed. */
extern int lbl_00135448;
#define timer_mode lbl_00135448

/* The file's .data stays in the asm: timerFYB_descs (0x18 entries, then
   BarColor) and the format strings, unpooled, one copy per use. */
extern TIMERDESCFYB lbl_0012E7F0[0x18];
#define timerFYB_descs lbl_0012E7F0
extern char lbl_0012EB10[]; /* "   60          30          20 " */
extern char lbl_0012EB30[]; /* "(%03d)%d" */
extern char lbl_0012EB3C[]; /* "   60    30    20    15    12 " */
extern char lbl_0012EB5C[]; /* "(%03d)%d" */
extern char lbl_0012EB68[]; /* "%d" */
extern char lbl_0012EB6C[]; /* "(%03d)%d" */
extern char lbl_0012EB78[]; /* "(%03d)%d" */
extern char lbl_0012EB84[]; /* "(%03d)%d" */
extern char lbl_0012EB90[]; /* "(%03d)%d" */

static void BlitQuad(int col, int x, int y, int width, int height)
{
    struct blitinst *b;

    if (width > 0) {
        b = MBNewTempQuad();
        MBBlitSetPos(b, x, y, 1.0f);
        MBBlitSetSize(b, width, height);
        MBBlitSetColor(b, col);
    }
}

int timer_print(int y)
{
    int yblit;
    unsigned int frametot;
    int i;
    int level;
    unsigned int t;
    int x;
    int h;

    frametot = TimersFYB[4].last_frame >> 10;
    if (frametot <= 0)
        frametot = 1000000;
    y = 20;
    yblit = y;
    XYPrintBlackBG = 1;
    if (timer_mode == 3) {
        xyechofc1(0xffffff, 0xf0, 0xc, lbl_0012EB10);
        for (i = 0; i < 0x4a; i++) {
            level = extern_timerFYB_descs[i].level;
            if (level >= 0) {
                t = extern_timersFYB[i].last_frame >> 10;
                if (extern_timersFYB[i].last_frame && !t)
                    t = 1;
                xyechofc1(extern_timerFYB_descs[i].color, 0, y, lbl_0012EB30, t * 100 / frametot, t);
                xyechofc1(extern_timerFYB_descs[i].color, level * 8 + 0x58, y, extern_timerFYB_descs[i].name);
                t = t * 96 / 4882;
                BlitQuad(0x10101, 0xf1, y + 1, t, 4);
                BlitQuad(extern_timerFYB_descs[i].color, 0xf0, y + 2, t, 4);
                y += 8;
                yblit += 8;
            }
        }
        h = yblit - 0x14;
        for (x = 0xf0; x < 0x210; x += 0x60)
            BlitQuad(0xffffff, x, 0x14, 2, h);
    }
    if (timer_mode == 2) {
        xyechofc1(0xffffff, 0xf0, y - 8, lbl_0012EB3C);
        for (i = 0; i < 0x18; i++) {
            level = timerFYB_descs[i].level;
            if (level >= 0) {
                t = TimersFYB[i].last_frame >> 10;
                xyechofc1(timerFYB_descs[i].color, 0, y, lbl_0012EB5C, t * 100 / frametot, t);
                xyechofc1(timerFYB_descs[i].color, level * 8 + 0x58, y, timerFYB_descs[i].name);
                t = t * 48 / 4882;
                BlitQuad(0x10101, 0xf1, yblit + 1, t, 4);
                BlitQuad(timerFYB_descs[i].color, 0xf0, yblit + 2, t, 4);
                y += 8;
                yblit += 8;
            }
        }
        h = yblit - 0x14;
        for (x = 0xf0; x < 0x210; x += 0x30)
            BlitQuad(0xffffff, x, 0x14, 2, h);
    }
    if (timer_mode == 5) {
        for (i = 0; i < 0x18; i++) {
            xyechofc1(timerFYB_descs[i].color, 0, y, lbl_0012EB68, TimersFYB[i].last_frame >> 10);
            y += 8;
            yblit += 8;
        }
    }
    if (timer_mode == 1) {
        t = TimersFYB[4].last_frame >> 10;
        level = timerFYB_descs[4].level;
        xyechofc1(0xffffff, 0, y, lbl_0012EB6C, t * 100 / frametot, t);
        x = level * 8 + 0x48;
        xyechofc1(0xffffff, x, y, timerFYB_descs[4].name);
        y += 8;
        t = TimersFYB[5].last_frame >> 10;
        xyechofc1(0xffffff, 0, y, lbl_0012EB78, t * 100 / frametot, t);
        xyechofc1(0xffffff, x, y, timerFYB_descs[5].name);
        y += 8;
        t = TimersFYB[8].last_frame >> 10;
        xyechofc1(0xffffff, 0, y, lbl_0012EB84, t * 100 / frametot, t);
        xyechofc1(0xffffff, x, y, timerFYB_descs[8].name);
        y += 8;
        t = TimersFYB[0].last_frame >> 10;
        xyechofc1(0xffffff, 0, y, lbl_0012EB90, t * 100 / frametot, t);
        xyechofc1(0xffffff, x, y, timerFYB_descs[0].name);
        y += 8;
        yblit += 0x20;
    }
    if (timer_mode == 4) {
        for (i = 0; i < 2; i++) {
            t = (TimersFYB[i].last_frame >> 10) * 48 / 4882;
            BlitQuad(0x10101, 0xf1, yblit + 1, t, 4);
            BlitQuad(timerFYB_descs[i].color, 0xf0, yblit + 2, t, 4);
            yblit += 8;
            y += 8;
        }
        h = yblit - 0x14;
        for (x = 0xf0; x < 0x210; x += 0x30)
            BlitQuad(0xffffff, x, 0x14, 2, h);
    }
    XYPrintBlackBG = 0;
    return y;
}
