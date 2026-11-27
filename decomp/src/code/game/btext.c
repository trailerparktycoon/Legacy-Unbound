/* code\game\btext.c, font_init_desc to DrawScrollListText (0x1FD90-0x210B0),
 * with the file's .bss: fonts, the string tables and the text drawing calls.
 * DrawStringTextMulti (btext.2.c, non-matching) and DrawStringTextMLines
 * (btext_2.c) follow. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "game/btext.h"

/* The empty debug print (ICF folded into AudioEndGame). */
void AudioEndGame(void);
#define printf ((void (*)())AudioEndGame)

/* The FontMessage field DrawGlowText sets (code\mb\mb_font.c's type,
 * mb/mb_font.h). The String pointer before it keeps AltTex where the
 * header has it on 64-bit builds too. */
struct FontMessage {
    char pad00[0x10];
    char *String;                /* 0x10 */
    char pad14[0x12];
    short AltTex;                /* 0x26 */
};

struct FontMessage *MBDrawText(int x, int y, char *str);
unsigned int MBSetFontFlags(unsigned int flags);
unsigned int MBSetFontColor(unsigned int color);
unsigned int MBSetFontAlpha(unsigned int alpha);
void MBSetFontScaleSpace(float scale_x, float scale_y);
char MBSetupWad(struct WAD *wad, void *base);
void *MBGetFromWad(struct WAD *wad, unsigned int tag, int *length);

extern volatile unsigned int vb_counter;
extern int XYPrintfUseMBFonts;
extern int language;
/* btext.c .data (src/data/code/game/btext.c and btext.2.c, and asm). */
extern char *font_desc[13];
extern int font_space[13];
extern int hilite_color;
extern int hilite_fade;
extern int hilite_fade_hold;
extern int glow_font;
extern int scroll_level_msg;
extern float DrawStringScale;
extern float OldStringScale;
/* ScrollTextDesc: "scroll", "hints". */
extern char *lbl_00119048[2];
#define ScrollTextDesc lbl_00119048

/* Communal buffers (PDB 0xC5C420, 0xC5C840 and 0xC5CD40, less 0x70380). */
extern char lbl_00BEC0A0[];
extern char lbl_00BEC4C0[];
extern char lbl_00BEC9C0[];
#define drawtextstr lbl_00BEC0A0
#define ds_mstr lbl_00BEC4C0
#define ds_mfmt lbl_00BEC9C0

/* .data strings. */
extern char lbl_00119050[]; /* "%s_j.rom" */
extern char lbl_0011905C[]; /* "%s_e.rom" */
extern char lbl_00119084[]; /* "text" */
extern char lbl_001191B0[]; /* "SCROLLS%s" */
extern char lbl_001191C4[]; /* "DrawStringText: Msg=%d idx=%d > max" */
extern char lbl_001191E8[]; /* "DrawScrollText: ..." */
extern char lbl_0011920C[]; /* "DrawStringTextMulti: ..." */
extern char lbl_00119238[]; /* "DrawStringTextMLines: ..." */
extern char lbl_00119264[]; /* "\n" */

/* The WAD tags: each 4-character literal is a copy of its own, and each
 * character is read from a different copy. */
#define TAGC(a) ((char)lbl_##a[0])
#define TAG(a, b, c, d) ((((TAGC(a) << 8) | TAGC(b)) << 8 | TAGC(c)) << 8 | TAGC(d))
extern char lbl_0011908C[], lbl_00119095[], lbl_0011909E[], lbl_001190A7[];
extern char lbl_001190AC[], lbl_001190B5[], lbl_001190BE[], lbl_001190C7[];
extern char lbl_001190CC[], lbl_001190D5[], lbl_001190DE[], lbl_001190E7[];
extern char lbl_001190EC[], lbl_001190F5[], lbl_001190FE[], lbl_00119107[];
extern char lbl_0011910C[], lbl_00119115[], lbl_0011911E[], lbl_00119127[];
extern char lbl_0011912C[], lbl_00119135[], lbl_0011913E[], lbl_00119147[];
extern char lbl_0011914C[], lbl_00119155[], lbl_0011915E[], lbl_00119167[];
extern char lbl_0011916C[], lbl_00119175[], lbl_0011917E[], lbl_00119187[];
extern char lbl_0011918C[], lbl_00119195[], lbl_0011919E[], lbl_001191A7[];

/* The file's .bss (bssunit.py --module BTEXT.OBJ). */
int shadow_color = 0;
struct FontInfo *font_info[14] = {0};
int stringtext_y = 0;
int stringtext_dy = 0;
int hilite_tex = 0;

#if GDL_PTR32
/* The font file is a FontInfo, then its letters; it is used in place. */
#define FONT_SETUP(f, file, idx, name) \
    ((f) = (file), (f)->Name = (name), (f)->Letters = (struct FontLetter *)((f) + 1))
#else
/* A 64-bit FontInfo doesn't fit the file's (btext.h), so font slot idx
 * gets a host one that reads the file where its 32-bit layout has the
 * fields. The file isn't changed. */
static struct FontInfo font_info_host[14];
#define FONT_SETUP(f, file, idx, name) ((f) = FontFromFile(&font_info_host[idx], (file), (name)))

static struct FontInfo *FontFromFile(struct FontInfo *f, void *file, char *name)
{
    f->Name = name;
    f->Height = *(int *)((char *)file + FONTFILE_HEIGHT);
    f->Letters = (struct FontLetter *)((char *)file + FONTFILE_LETTERS);
    return f;
}
#endif

static void font_init_desc(int idx, char *fontdesc, int space)
{
    char desc[0x80];
    struct FontInfo *f;
    int font_max, blit_max;

    sprintf(desc, lbl_00119028, fontdesc);
    FONT_SETUP(f, AllocFile(lbl_00119030, desc), idx, fontdesc);
    if (idx >= 10 && idx <= 11) {
        font_max = 0x100;
        blit_max = 0xD2;
    } else if (idx == 12) {
        font_max = 0x100;
        blit_max = 0x64;
    } else {
        font_max = 0x80;
        blit_max = font_max;
    }
    MBNewFont(f, space, font_max, blit_max);
    font_info[idx] = f;
}

void FontInit(void)
{
    MBInitFonts();
    shadow_color = 0;
}

void FontInitSpecial(char *desc, int space)
{
    char tbuf[0x80];
    struct FontInfo *f;

    sprintf(tbuf, lbl_00119028, desc);
    FONT_SETUP(f, AllocFile(lbl_00119030, tbuf), 13, desc);
    MBNewFont(f, space, 0x80, 0x80);
    font_info[13] = f;
}

void FontSetShadowColor(int color)
{
    shadow_color = color;
}

/* The next newline in s, or 0; inlined (TextMLines' loop). */
static char *NextLine(char *s)
{
    while (*s) {
        if (*s == '\n')
            return s;
        s++;
    }
    return 0;
}

int FixMLineText(char *instr, char *outstr, char **strp)
{
    char *s;
    int n;

    if (outstr) {
        strcpy(outstr, instr);
        s = outstr;
    } else {
        s = instr;
    }
    for (n = 0;; n++) {
        if (strp)
            strp[n] = s;
        if ((s = NextLine(s)) == 0)
            break;
        if (outstr)
            *s = 0;
        if (n >= 15)
            break;
        s++;
    }
    return n + 1;
}

int TextMLines(char *instr)
{
    char *s = instr;
    int n;

    for (n = 0; (s = NextLine(s)) != 0; n++) {
        if (n >= 15)
            break;
        s++;
    }
    return n + 1;
}

int FontStringWidth(char *s, int font, float scale)
{
    int old;
    int w;

    font &= 0xFF;
    old = MBSetFont(font);
    MBSetFontScale(scale, 0);
    w = MBFontStringWidth(s);
    if (old != font)
        MBSetFont(old);
    return w;
}

int FontHeight(int font, float scale)
{
    return (int)(MBFontHeight(font) * scale);
}

int TextHeightMLines(int font, float scale, char *str)
{
    int h = (int)(MBFontHeight(font) * scale);
    return TextMLines(str) * h;
}

static void StringInitSub(char *prefix, struct STRINGINFO *sinfo)
{
    int nlistoff;
    char tbuf[0x40];
    int ntext;
    int ndefs;
    int i;
    int ntextoff;
    unsigned int j;

    if (prefix) {
        if (language == 1)
            sprintf(tbuf, lbl_00119050, prefix);
        else
            sprintf(tbuf, lbl_0011905C, prefix);
    } else if (language == 1) {
        strcpy(tbuf, "japanese.rom");
    } else {
        strcpy(tbuf, "english.rom");
    }
    MBSetupWad(&sinfo->Wad, AllocFile(lbl_00119084, tbuf));
    sinfo->Fonts = MBGetFromWad(&sinfo->Wad,
        TAG(0011908C, 00119095, 0011909E, 001190A7), &sinfo->NFonts);
    sinfo->Text = MBGetFromWad(&sinfo->Wad,
        TAG(001190AC, 001190B5, 001190BE, 001190C7), &ntext);
    sinfo->TextOff = MBGetFromWad(&sinfo->Wad,
        TAG(001190CC, 001190D5, 001190DE, 001190E7), &ntextoff);
    sinfo->Messages = MBGetFromWad(&sinfo->Wad,
        TAG(001190EC, 001190F5, 001190FE, 00119107), &sinfo->NMessages);
    sinfo->ListOff = MBGetFromWad(&sinfo->Wad,
        TAG(0011910C, 00119115, 0011911E, 00119127), &nlistoff);
    sinfo->Lists = MBGetFromWad(&sinfo->Wad,
        TAG(0011912C, 00119135, 0011913E, 00119147), &sinfo->NLists);
    sinfo->Defs = MBGetFromWad(&sinfo->Wad,
        TAG(0011914C, 00119155, 0011915E, 00119167), &ndefs);
    sinfo->MsgDefOff = MBGetFromWad(&sinfo->Wad,
        TAG(0011916C, 00119175, 0011917E, 00119187), &sinfo->NMsgDefs);
    sinfo->ListDefOff = MBGetFromWad(&sinfo->Wad,
        TAG(0011918C, 00119195, 0011919E, 001191A7), &sinfo->NListDefs);
    for (i = 0; i < sinfo->NFonts; i++) {
        sinfo->Fonts[i].fontid = 0;
        for (j = 0; j < sizeof(font_desc) / sizeof(font_desc[0]); j++) {
            if (!strcmp(sinfo->Fonts[i].desc, font_desc[j])) {
                sinfo->Fonts[i].fontid = j;
                break;
            }
        }
    }
}

static void StringInit(void)
{
    int i;

    StringInitSub(0, &GameText);
    for (i = 0; i < 2; i++)
        StringInitSub(ScrollTextDesc[i], &ScrollText[i]);
}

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

char *GetStringText(int msg, int idx, int *font)
{
    return GetStringTextSub(&GameText, msg, idx, font);
}

char *GetScrollText(int sidx, int msg, int idx, int *font)
{
    struct STRINGINFO *sinfo = &GameText;

    if (sidx >= 0)
        sinfo = &ScrollText[sidx];
    return GetStringTextSub(sinfo, msg, idx, font);
}

static int GetStringListMsgSub(struct STRINGINFO *sinfo, int list, int idx1)
{
    struct STRINGLIST *l = &sinfo->Lists[list];

    if (idx1 >= l->num)
        return -1;
    return sinfo->ListOff[l->first + idx1];
}

int GetStringListMsg(int list, int idx1)
{
    return GetStringListMsgSub(&GameText, list, idx1);
}

char *GetStringListText(int list, int idx1, int idx2, int *font)
{
    int msg = GetStringListMsgSub(&GameText, list, idx1);

    if (msg < 0)
        return 0;
    return GetStringText(msg, idx2, font);
}

float GetScrollScale(int sidx, int msg, int idx)
{
    struct STRINGINFO *sinfo = &GameText;

    if (sidx >= 0)
        sinfo = &ScrollText[sidx];
    return sinfo->Messages[msg].scale;
}

static int FindStringMessageSub(struct STRINGINFO *sinfo, char *desc)
{
    int i;

    for (i = 0; i < sinfo->NMsgDefs; i++) {
        int off = sinfo->MsgDefOff[i];
        if (!stricmp(sinfo->Defs + off, desc))
            break;
    }
    if (i >= sinfo->NMsgDefs)
        return -1;
    return i;
}

int FindScrollMessageList(int sidx, char *desc)
{
    return FindStringMessageSub(&ScrollText[sidx], desc);
}

void SetScrollLevelMsgList(int sidx, char *leveldesc)
{
    char tbuf[0x20];

    sprintf(tbuf, lbl_001191B0, leveldesc);
    scroll_level_msg = FindStringMessageSub(&ScrollText[sidx], tbuf);
}

float SetDrawStringScale(float scale)
{
    OldStringScale = DrawStringScale;
    DrawStringScale = scale;
    return OldStringScale;
}

float RestoreDrawStringScale(void)
{
    DrawStringScale = OldStringScale;
    return OldStringScale;
}

int ScrollTextListNum(int sidx, int list, int msg)
{
    struct STRINGINFO *sinfo = &GameText;

    if (sidx >= 0)
        sinfo = &ScrollText[sidx];
    return ScrollText[sidx].Messages[GetStringListMsgSub(sinfo, list, msg)].num;
}

int ScrollTextListMax(int sidx, int list)
{
    return ScrollText[sidx].Lists[list].num;
}

static int ScrollTextWidthSub(char *str, int font, float scale)
{
    int max;
    int maxw = 0;
    char *mstrp[0x10];
    int i;

    max = FixMLineText(str, ds_mstr, mstrp);
    for (i = 0; i < max; i++) {
        int w = FontStringWidth(mstrp[i], font, scale);
        if (w > maxw)
            maxw = w;
    }
    return maxw;
}

static int StringTextWidthSub(struct STRINGINFO *sinfo, int msg, int idx, float scale)
{
    struct STRINGMSG *m = &sinfo->Messages[msg];
    int font;
    int w = 0;
    int i;

    scale *= m->scale;
    font = sinfo->Fonts[m->font].fontid;
    if (idx >= 0) {
        char *s;
        if (idx >= m->num)
            return 0;
        s = sinfo->Text + sinfo->TextOff[m->first + idx];
        w = ScrollTextWidthSub(s, font, scale);
    } else {
        for (i = 0; i < m->num; i++) {
            char *s = sinfo->Text + sinfo->TextOff[m->first + i];
            int t = ScrollTextWidthSub(s, font, scale);
            if (t > w)
                w = t;
        }
    }
    return w;
}

int StringTextWidth(int msg, int idx, float scale)
{
    return StringTextWidthSub(&GameText, msg, idx, scale);
}

int ScrollTextWidth(int sidx, int msg, int idx, float scale)
{
    struct STRINGINFO *sinfo = &GameText;

    if (sidx >= 0)
        sinfo = &ScrollText[sidx];
    if (msg < 0) {
        msg = scroll_level_msg;
        if (msg < 0)
            return 0;
    }
    return StringTextWidthSub(sinfo, msg, idx, scale);
}

static int StringTextHeightSub(struct STRINGINFO *sinfo, int msg, int idx, int dy, float scale)
{
    struct STRINGMSG *m = &sinfo->Messages[msg];
    int font = sinfo->Fonts[m->font].fontid;
    int h;
    int total;
    int i;

    if (dy < 0)
        dy = stringtext_dy;
    scale *= m->scale;
    h = FontHeight(font, scale);
    total = 0;
    if (idx >= 0) {
        if (idx >= m->num)
            return 0;
        total = TextMLines(sinfo->Text + sinfo->TextOff[m->first + idx]) * (h + dy);
    } else {
        for (i = 0; i < m->num; i++)
            total += TextMLines(sinfo->Text + sinfo->TextOff[m->first + i]) * (h + dy);
    }
    return total;
}

int StringTextHeight(int msg, int idx, int dy, float scale)
{
    return StringTextHeightSub(&GameText, msg, idx, dy, scale);
}

int ScrollTextHeight(int sidx, int msg, int idx, int dy, float scale)
{
    struct STRINGINFO *sinfo = &GameText;

    if (sidx >= 0)
        sinfo = &ScrollText[sidx];
    if (msg < 0) {
        msg = scroll_level_msg;
        if (msg < 0)
            return 0;
    }
    return StringTextHeightSub(sinfo, msg, idx, dy, scale);
}

int StringTextNum(int msg)
{
    return GameText.Messages[msg].num;
}

int ScrollTextNum(int sidx, int msg)
{
    struct STRINGINFO *sinfo = &GameText;

    if (sidx >= 0)
        sinfo = &ScrollText[sidx];
    return sinfo->Messages[msg].num;
}

void DrawGlowText(int x, int y, float scale, char *text)
{
    int t = vb_counter % (hilite_fade * 2 + hilite_fade_hold);
    int f2 = hilite_fade * 2;
    unsigned int oldflags;
    struct FontMessage *msg;

    if (t > f2)
        t = 0;
    else if (t > hilite_fade)
        t = f2 - t;
    MBSetFontScale(scale, scale);
    oldflags = MBSetFontFlags(0x4000);
    MBSetFont(glow_font);
    MBSetFontColor(hilite_color);
    MBSetFontAlpha(0x7F - (t * 0xFF + hilite_fade - 1) / hilite_fade / 2);
    msg = MBDrawText(x, y, text);
    msg->AltTex = hilite_tex;
    MBSetFontFlags(oldflags);
    MBSetFontColor(0xFFFFFF);
    MBSetFontAlpha(0);
    MBDrawText(x, y, text);
    MBSetFontScale(1.0f, 1.0f);
    stringtext_y = y + FontHeight(glow_font, scale);
}

int DrawGlowTextMLines(int x, int y, float scale, char *text)
{
    char *mstrp[0x10];
    int h = FontHeight(glow_font, scale);
    int n = FixMLineText(text, drawtextstr, mstrp);
    int i;

    if (y < 0)
        y = -y - n * h / 2;
    for (i = 0; i < n; i++) {
        DrawGlowText(x, y, scale, mstrp[i]);
        y += h;
    }
    stringtext_y = n * h + y;
    return n * h;
}

void LoadFonts(void)
{
    unsigned int i;

    StringInit();
    for (i = 0; i < sizeof(font_desc) / sizeof(font_desc[0]); i++)
        font_init_desc(i, font_desc[i], font_space[i]);
    XYPrintfUseMBFonts = 1;
}

struct FontMessage *DrawTextSub(int x, int y, int font, int color, float scale,
                                float spscale, char *str)
{
    unsigned int oldflags = 0;
    struct FontMessage *msg;
    int f = font & 0xFF;

    if (y > 0 && (y & 0x1000)) {
        y &= ~0x1000;
        y -= FontHeight(font, scale) / 2;
    }
    if (spscale > 0.0)
        spscale = scale * spscale;
    else if (spscale < 0.0)
        spscale = -spscale;
    else
        spscale = 1.0f;
    MBSetFont(f);
    if (font & 0x200) {
        oldflags = MBSetFontFlags(0);
        MBSetFontFlags(oldflags | 0x100);
    }
    if (font & 0x100) {
        float s;
        MBSetFontColor(shadow_color);
        s = scale * 1.18;
        MBSetFontScale(s, s);
        MBSetFontScaleSpace(spscale, scale);
        MBDrawText(x - 2, y - 2, str);
    }
    MBSetFontColor(color);
    MBSetFontScale(scale, scale);
    MBSetFontScaleSpace(spscale, scale);
    msg = MBDrawText(x, y, str);
    if (font & 0x200)
        MBSetFontFlags(oldflags);
    if (spscale != 1.0)
        MBSetFontScaleSpace(1.0f, 1.0f);
    return msg;
}

struct FontMessage *DrawText(int x, int y, int font, int color, char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vsprintf(drawtextstr, fmt, args);
    return DrawTextSub(x, y, font, color, 1.0f, 1.0f, drawtextstr);
}

struct FontMessage *DrawTextScaled(int x, int y, int font, int color, float scale, char *str)
{
    return DrawTextSub(x, y, font, color, scale, 1.0f, str);
}

int DrawTextMLines(int x, int y, int font, int color, float scale, char *str)
{
    char *mstrp[0x10];
    int h = FontHeight(font, scale);
    int n = FixMLineText(str, drawtextstr, mstrp);
    int i;

    for (i = 0; i < n; i++) {
        DrawTextSub(x, y, font, color, scale, 1.0f, mstrp[i]);
        y += h;
    }
    return n * h;
}

static struct FontMessage *DrawStringTextSub(struct STRINGINFO *sinfo, int msg, int x,
                                             int y, int dy, int font, int color)
{
    int max;
    float spscale;
    float scale;
    char *mstrp[0x10];
    struct FontMessage *first = 0;
    struct FontMessage *fm;
    int i;

    if (dy < 0)
        dy = stringtext_dy;
    scale = DrawStringScale * sinfo->Messages[msg].scale;
    spscale = sinfo->Messages[msg].sscale;
    dy += FontHeight(font, scale);
    max = FixMLineText(drawtextstr, ds_mstr, mstrp);
    for (i = 0; i < max; i++) {
        fm = DrawTextSub(x, y, font, color, scale, spscale, mstrp[i]);
        if (!first)
            first = fm;
        y += dy;
    }
    stringtext_y = y;
    return first;
}

struct FontMessage *DrawStringText(int x, int y, int font, int color, int msg, int idx, ...)
{
    int m = msg;
    int sfont;
    char *text;
    va_list args;

    text = GetStringText(m, idx, &sfont);
    if (!text) {
        printf(lbl_001191C4, m, idx);
        return 0;
    }
    if (font < 0 || (font < 10 && sfont >= 10))
        font = sfont;
    va_start(args, idx);
    vsprintf(drawtextstr, text, args);
    return DrawStringTextSub(&GameText, m, x, y, -1, font, color);
}

struct FontMessage *DrawScrollText(int sidx, int x, int y, int dy, int font, int color,
                                   int msg, int idx)
{
    struct STRINGINFO *sinfo = &GameText;
    int sfont;
    char *text;

    if (sidx >= 0)
        sinfo = &ScrollText[sidx];
    if (msg < 0) {
        msg = scroll_level_msg;
        if (scroll_level_msg < 0)
            return 0;
    }
    text = GetScrollText(sidx, msg, idx, &sfont);
    if (!text) {
        printf(lbl_001191E8, msg, idx);
        return 0;
    }
    if (font < 0 || (font < 10 && sfont >= 10))
        font = sfont;
    strcpy(drawtextstr, text);
    return DrawStringTextSub(sinfo, msg, x, y, dy, font, color);
}

struct FontMessage *DrawScrollListText(int sidx, int x, int y, int dy, int font, int color,
                                       int list, int msg, int idx)
{
    struct STRINGINFO *sinfo = &GameText;
    int m;

    if (sidx >= 0)
        sinfo = &ScrollText[sidx];
    m = GetStringListMsgSub(sinfo, list, msg);
    if (y < 0)
        y = -y - StringTextHeightSub(&ScrollText[sidx], m, idx, dy, DrawStringScale) / 2;
    return DrawScrollText(sidx, x, y, dy, font, color, m, idx);
}
