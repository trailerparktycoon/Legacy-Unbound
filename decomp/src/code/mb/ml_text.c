/* code\mb\ml_text.c */
#include <stdarg.h>

extern int text_y;
extern int text_color;
extern int screen_dirty;
extern int DoDebug;
extern int XYPrintBlackBG;
extern int XYPrintPriority;
extern int lbl_0012E7EC; /* initialised to 1; every xy* print checks it */

int vsprintf(char *buf, const char *fmt, va_list ap);
unsigned int MBSetFontColor(unsigned int color);
unsigned int *MBDrawSysText(int x, int y, char *str);

void text_clear(void)
{
    screen_dirty = 0;
}

int text_set_color(int color)
{
    int old = text_color;

    if (color == -1)
        color = 0xFF0000;
    text_color = color;
    return old;
}

/* The body every xy* print shares: format at text row y (the next row when
   y is -1), draw at (X, Y) in the given colour, flag the message. */
#define XYPRINT(color, X, Y)                                    \
    do {                                                        \
        char str[0x46];                                         \
        va_list ap;                                             \
        unsigned int old;                                       \
        unsigned int *msg;                                      \
                                                                \
        if (y == -1)                                            \
            y = text_y++;                                       \
        else                                                    \
            text_y = y + 1;                                     \
        va_start(ap, fmt);                                      \
        vsprintf(str, fmt, ap);                                 \
        old = MBSetFontColor(color);                            \
        msg = MBDrawSysText(X, Y, str);                         \
        MBSetFontColor(old);                                    \
        if (msg) {                                              \
            if (XYPrintBlackBG)                                 \
                *msg |= 0x40000;                                \
            if (XYPrintPriority)                                \
                *msg |= 8;                                      \
        }                                                       \
    } while (0)

void xyechof(int x, int y, const char *fmt, ...)
{
    if (lbl_0012E7EC)
        XYPRINT(text_color, x * 8, y * 8);
}

void xyechofc(int color, int x, int y, const char *fmt, ...)
{
    if (lbl_0012E7EC)
        XYPRINT(color, x * 8, y * 8);
}

void xyechofc1(int color, int x, int y, const char *fmt, ...)
{
    if (lbl_0012E7EC)
        XYPRINT(color, x, y);
}

void xyprintf(int x, int y, const char *fmt, ...)
{
    if (!lbl_0012E7EC)
        return;
    if (DoDebug) {
        XYPRINT(text_color, x * 8, y * 8);
        screen_dirty = 1;
    } else if (screen_dirty) {
        screen_dirty = 0;
    }
}

void xyprintfc(int color, int x, int y, const char *fmt, ...)
{
    if (!lbl_0012E7EC)
        return;
    if (DoDebug) {
        XYPRINT(color, x * 8, y * 8);
        screen_dirty = 1;
    } else if (screen_dirty) {
        screen_dirty = 0;
    }
}

void text_init(void)
{
    text_color = 0xFF0000;
    screen_dirty = 0;
    text_y = 0;
}
