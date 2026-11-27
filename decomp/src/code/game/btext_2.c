/* code\game\btext.c, DrawStringTextMLines (0x211D0-0x213E0). DrawStringTextMulti
 * before it is btext.2.c (non-matching). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "game/btext.h"

/* The empty debug print (ICF folded into AudioEndGame). */
void AudioEndGame(void);
#define printf ((void (*)())AudioEndGame)

struct FontMessage;
struct FontMessage *DrawTextSub(int x, int y, int font, int color, float scale,
                                float spscale, char *str);

extern float DrawStringScale;
/* Communal buffers (PDB 0xC5C420, 0xC5C840 and 0xC5CD40, less 0x70380). */
extern char lbl_00BEC0A0[];
extern char lbl_00BEC4C0[];
extern char lbl_00BEC9C0[];
#define drawtextstr lbl_00BEC0A0
#define ds_mstr lbl_00BEC4C0
#define ds_mfmt lbl_00BEC9C0
extern char lbl_00119238[]; /* "DrawStringTextMLines: Msg=%d idx=%d > max" */
extern char lbl_00119264[]; /* "\n" */

static char *GetStringTextSub(struct STRINGINFO *sinfo, int msg, int idx, int *font)
{
    struct STRINGMSG *m = &sinfo->Messages[msg];
    int off;

    if (idx >= m->num)
        return 0;
    off = sinfo->TextOff[m->first + idx];
    if (font && m->font >= 0)
        *font = sinfo->Fonts[m->font].fontid;
    return sinfo->Text + off;
}

/* GetStringText, inlined here as in the original. */
static char *GetStringTextIn(int msg, int idx, int *font)
{
    return GetStringTextSub(&GameText, msg, idx, font);
}
#define GetStringText GetStringTextIn

int DrawStringTextMLines(int x, int y, int dy, int font, int color, int msg, ...)
{
    struct STRINGMSG *m = &GameText.Messages[msg];
    float spscale;
    int idx = 0;
    float scale;
    char *mstrp[0x10];
    int sfont;
    int h;
    int i;
    int n;
    char *text;
    va_list args;

    if (dy < 0)
        dy = stringtext_dy;
    spscale = m->sscale;
    scale = DrawStringScale * m->scale;
    sfont = GameText.Fonts[m->font].fontid;
    if (font < 0 || (font < 10 && sfont >= 10))
        font = sfont;
    h = (int)(MBFontHeight(font) * scale);
    dy += h;
    if (y & 0x1000) {
        y &= ~0x1000;
        y -= ((m->num - 1) * dy + h) / 2;
    }
    ds_mfmt[0] = 0;
    for (i = 0; i < m->num; i++) {
        if (i == 0x10)
            break;
        text = GetStringText(msg, idx++, 0);
        if (!text) {
            if (!i)
                printf(lbl_00119238, msg, idx);
            break;
        }
        strcat(ds_mfmt, text);
        strcat(ds_mfmt, lbl_00119264);
    }
    va_start(args, msg);
    n = i;
    vsprintf(ds_mstr, ds_mfmt, args);
    FixMLineText(ds_mstr, drawtextstr, mstrp);
    for (i = 0; i < n; i++) {
        DrawTextSub(x, y, font, color, scale, spscale, mstrp[i]);
        y += dy;
    }
    stringtext_y = y;
    return y;
}
