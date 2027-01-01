/* Quick chat's messages over the game (docs/netplay.md, "Quick chat"):
 * up to three of the last ones said in the session, top left, each the
 * hero's name in the hero's colour and the phrase in white, in the game's
 * menu font. Each shows for CHAT_SHOW_MS and fades out over the last
 * CHAT_FADE_MS. A player who leaves, loses the connection or joins
 * mid-game gets a line there too ("left the game").
 *
 * net.c tells this file of a message (gdl_net_chat_hook) or of a player
 * (gdl_net_player_hook) from its frame, never from a replayed one, and the
 * game's text pass (MBRenderText, through src/game/patches.txt) draws them
 * after its own text, only in frames that are drawn: a rollback's replayed
 * frames draw nothing. The glyphs go straight to DrawBlit, as
 * MBRenderText's do, from a blit of this file's own; nothing goes into the
 * game's message list (messages[], which is game state).
 * The game's memory is only read: the fonts' letter tables, and the
 * player's name and colour. */
#include <stdio.h>
#include <string.h>

#include "gdl_net.h"
#include "gdl_platform.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"
#include "shared/player.h"

void MBBlitScaleSize(struct blitinst *blit, float scalex, float scaley);
void DrawBlit(struct blitinst *blit);
extern int OPTMENU_FONT;
extern unsigned int player_pal[];

#define CHAT_LINES 3
#define CHAT_SHOW_MS 3500u
#define CHAT_FADE_MS 600u
#define CHAT_X 24
#define CHAT_Y 24
#define CHAT_SCALE 0.5f

static struct chat_line {
    int port;
    const char *words;
    uint64_t at_ms;
    int gone;         /* the player is out: the name and colour stay as they were then */
    unsigned int pal; /* the hero's colour, 0xRRGGBB */
    char name[16];
} lines[CHAT_LINES];
static int nlines;

/* Game time: in a session the fixed clock moves 34 ms a frame, held to real
 * time (net.c), and replayed frames draw nothing. */
static uint64_t now_ms(void)
{
    return gdl_clock_us() / 1000u;
}

/* The line's hero as the game has it now: its name, "Player 3" before it has
 * one, and its colour. A player who left since keeps the last ones (the
 * game clears the name: inactivate_player). */
static void take_hero(struct chat_line *l)
{
    const struct player *p = &players[l->port];

    if (l->gone || (l->name[0] && !p->save.name[0]))
        return;
    l->pal = (unsigned)p->plyr_color < 4 ? player_pal[p->plyr_color] : 0xFFFFFFu;
    memcpy(l->name, p->save.name, 8);
    l->name[8] = 0;
    if (!l->name[0])
        snprintf(l->name, sizeof(l->name), "Player %d", l->port + 1);
}

/* From net.c's frame: the newest at the bottom, the oldest pushed out. */
static void line_add(int port, const char *words, int gone)
{
    struct chat_line *l;

    if (port < 0 || port > 3 || !words)
        return;
    if (nlines == CHAT_LINES) {
        memmove(&lines[0], &lines[1], sizeof(lines[0]) * (CHAT_LINES - 1));
        nlines--;
    }
    l = &lines[nlines++];
    memset(l, 0, sizeof(*l));
    l->port = port;
    l->words = words;
    l->at_ms = now_ms();
    take_hero(l);
    l->gone = gone;
}

static void chat_said(int port, int phrase)
{
    line_add(port, gdl_net_chat_phrase(phrase), 0);
}

static void player_went(int port, int what)
{
    const char *words = gdl_net_player_words(what);

    /* What the screen says, for ci.py's who_check. */
    if (words)
        printf("gdl: net: shown: player %d %s\n", port + 1, words);
    line_add(port, words, what != GDL_NET_JOINED);
}

void gdl_quick_chat_install(void)
{
    gdl_net_chat_hook = chat_said;
    gdl_net_player_hook = player_went;
}

/* The game's text colour for an 0xRRGGBB colour (MBSetFontColor's), with
 * alpha 0-0x80. */
static unsigned int text_argb(unsigned int rgb, unsigned int alpha)
{
    return (((rgb >> 1) & 0x7F7F7Fu) + 0x10101u) | alpha << 24;
}

/* One string at (x, y) in the 512 x 384 screen, as MBRenderText draws a
 * plain font's: the x after it. */
static int draw_string(struct Font *font, int fi, int x, int y, float scale, unsigned int argb, const char *str)
{
    struct blitinst_letter blit;
    int space = (int)(mbfont_space[fi] * scale);

    memset(&blit, 0, sizeof(blit));
    for (const unsigned char *s = (const unsigned char *)str; *s; s++) {
        int c = *s, w;
        if (c >= font->NLetters)
            continue;
        w = font->Letters[c].blitw;
        if (!w) {
            if (c == ' ')
                x += space;
            continue;
        }
        memcpy(&blit.tex_idx, &font->Letters[c].tex_idx, 0x18);
        blit.flags = 0;
        blit.argb[0] = argb;
        blit.x = (unsigned short)(int)(x * pbg->blit_p->scale_x + 0.5f);
        blit.y = (unsigned short)(int)(y * pbg->blit_p->scale_y + 0.5f);
        blit.z = (unsigned int)(int)(0.25f * 32.0f);
        MBBlitScaleSize((struct blitinst *)&blit, scale, scale);
        DrawBlit((struct blitinst *)&blit);
        x += (int)(w * scale);
    }
    return x;
}

/* From MBRenderText, after the game's own text (src/game/patches.txt). */
void gdl_quick_chat_draw(void)
{
    uint64_t now = now_ms();
    int fi = OPTMENU_FONT, n = 0;
    struct Font *font;

    /* Gone after CHAT_SHOW_MS, or at once if the clock went back. */
    while (nlines && (now > lines[0].at_ms ? now - lines[0].at_ms >= CHAT_SHOW_MS : lines[0].at_ms - now > 1000u)) {
        memmove(&lines[0], &lines[1], sizeof(lines[0]) * (CHAT_LINES - 1));
        nlines--;
    }
    if (!nlines || !gdl_net_active() || fi < 0 || fi >= font_count || !(font = fonts[fi]) || !font->Letters ||
        !pbg || !pbg->blit_p)
        return;
    for (int i = 0; i < nlines; i++) {
        struct chat_line *l = &lines[i];
        uint64_t age = now > lines[i].at_ms ? now - lines[i].at_ms : 0;
        unsigned int alpha = 0x80;
        int y = CHAT_Y + n * (int)(font->Height * CHAT_SCALE + 3), x;

        if (age > CHAT_SHOW_MS - CHAT_FADE_MS)
            alpha = (unsigned int)(0x80 * (CHAT_SHOW_MS - age) / CHAT_FADE_MS);
        take_hero(l);
        /* A dark copy a pixel down and right under each, to read over any
         * floor. */
        x = draw_string(font, fi, CHAT_X + 1, y + 1, CHAT_SCALE, text_argb(0, alpha), l->name);
        draw_string(font, fi, x + (int)(mbfont_space[fi] * CHAT_SCALE) * 2, y + 1, CHAT_SCALE, text_argb(0, alpha),
                    l->words);
        x = draw_string(font, fi, CHAT_X, y, CHAT_SCALE, text_argb(l->pal, alpha), l->name);
        draw_string(font, fi, x + (int)(mbfont_space[fi] * CHAT_SCALE) * 2, y, CHAT_SCALE,
                    text_argb(0xFFFFFFu, alpha), l->words);
        n++;
    }
}
