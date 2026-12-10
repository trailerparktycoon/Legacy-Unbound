/* Quick chat's messages over the game (docs/netplay.md, "Quick chat"):
 * up to three of the last ones said in the session, top left, each the
 * hero's name in the hero's colour and the phrase in white, in the game's
 * menu font. Each shows for CHAT_SHOW_MS and fades out over the last
 * CHAT_FADE_MS.
 *
 * net.c tells this file of a message (gdl_net_chat_hook) from its frame,
 * and the game's text pass (MBRenderText, through src/game/patches.txt)
 * draws them after its own text, only in frames that are drawn: a
 * rollback's replayed frames draw nothing. The glyphs go straight to
 * DrawBlit, as MBRenderText's do, from a blit of this file's own; nothing
 * goes into the game's message list (messages[], which is game state).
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

static struct {
    int port, phrase;
    uint64_t at_ms;
} lines[CHAT_LINES];
static int nlines;

/* Game time: in a session the fixed clock moves 34 ms a frame, held to real
 * time (net.c), and replayed frames draw nothing. */
static uint64_t now_ms(void)
{
    return gdl_clock_us() / 1000u;
}

/* From net.c's frame: the newest at the bottom, the oldest pushed out. */
static void chat_said(int port, int phrase)
{
    if (port < 0 || port > 3 || !gdl_net_chat_phrase(phrase))
        return;
    if (nlines == CHAT_LINES) {
        memmove(&lines[0], &lines[1], sizeof(lines[0]) * (CHAT_LINES - 1));
        nlines--;
    }
    lines[nlines].port = port;
    lines[nlines].phrase = phrase;
    lines[nlines].at_ms = now_ms();
    nlines++;
}

void gdl_quick_chat_install(void)
{
    gdl_net_chat_hook = chat_said;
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
        const struct player *p = &players[lines[i].port];
        uint64_t age = now > lines[i].at_ms ? now - lines[i].at_ms : 0;
        unsigned int alpha = 0x80, pal;
        char name[16];
        int y = CHAT_Y + n * (int)(font->Height * CHAT_SCALE + 3), x;

        if (age > CHAT_SHOW_MS - CHAT_FADE_MS)
            alpha = (unsigned int)(0x80 * (CHAT_SHOW_MS - age) / CHAT_FADE_MS);
        pal = (unsigned)p->plyr_color < 4 ? player_pal[p->plyr_color] : 0xFFFFFFu;
        memcpy(name, p->save.name, 8);
        name[8] = 0;
        if (!name[0])
            snprintf(name, sizeof(name), "Player %d", lines[i].port + 1);
        /* A dark copy a pixel down and right under each, to read over any
         * floor. */
        x = draw_string(font, fi, CHAT_X + 1, y + 1, CHAT_SCALE, text_argb(0, alpha), name);
        draw_string(font, fi, x + (int)(mbfont_space[fi] * CHAT_SCALE) * 2, y + 1, CHAT_SCALE, text_argb(0, alpha),
                    (char *)gdl_net_chat_phrase(lines[i].phrase));
        x = draw_string(font, fi, CHAT_X, y, CHAT_SCALE, text_argb(pal, alpha), name);
        draw_string(font, fi, x + (int)(mbfont_space[fi] * CHAT_SCALE) * 2, y, CHAT_SCALE,
                    text_argb(0xFFFFFFu, alpha), gdl_net_chat_phrase(lines[i].phrase));
        n++;
    }
}
