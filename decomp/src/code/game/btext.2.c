/* code\game\btext.c, DrawStringTextMulti (0x210B0-0x211D0). */
#include "game/btext.h"

/* The empty debug print (ICF folded into AudioEndGame). */
void AudioEndGame(void);
#define printf ((void (*)())AudioEndGame)

struct FontMessage;
struct FontMessage *DrawTextSub(int x, int y, int font, int color, float scale,
                                float spscale, char *str);

extern float DrawStringScale;
extern char lbl_0011920C[]; /* "DrawStringTextMulti: Msg=%d idx=%d > max" */

static char *GetStringTextSub(struct STRINGINFO *sinfo, int msg, int idx, int *font)
{
    struct STRINGMSG *m = &sinfo->Messages[msg];

    if (idx >= m->num)
        return 0;
    if (font && m->font >= 0)
        *font = sinfo->Fonts[m->font].fontid;
    return sinfo->Text + sinfo->TextOff[m->first + idx];
}

/* GetStringText, inlined here as in the original. */
static char *GetStringTextIn(int msg, int idx, int *font)
{
    return GetStringTextSub(&GameText, msg, idx, font);
}
#define GetStringText GetStringTextIn

int DrawStringTextMulti(int x, int y, int dy, int font, int color, int msg)
{
    char *text;
    int i;
    int h;
    int sfont;
    float scale;
    float spscale;
    struct STRINGMSG *m = &GameText.Messages[msg];

    if (dy < 0)
        dy = stringtext_dy;
    scale = DrawStringScale * m->scale;
    spscale = m->sscale;
    sfont = GameText.Fonts[m->font].fontid;
    if (font < 0 || (font < 10 && sfont >= 10))
        font = sfont;
    h = (int)(MBFontHeight(font) * scale);
    dy += h;
    if (y & 0x1000) {
        y &= ~0x1000;
        y -= ((m->num - 1) * dy + h) / 2;
    }
    for (i = 0; (text = GetStringText(msg, i, 0)) != 0; i++) {
        DrawTextSub(x, y, font, color, scale, spscale, text);
        y += dy;
    }
    if (i == 0)
        printf(lbl_0011920C, msg, i);
    stringtext_y = y;
    return y;
}
