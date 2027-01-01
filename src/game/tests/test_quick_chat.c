/* Quick chat's lines over the game (src/game/quick_chat.c), read back from
 * what it draws: each says who and what, in the hero's own colour and white,
 * the newest under the others and none over another; each stays 3.5 seconds
 * and fades at the end; a fourth pushes the oldest out. Also what must not
 * break it: a name of the full eight letters or of none, a letter the font
 * lacks, no font yet, a phrase or player this version doesn't know, and a
 * clock that is set back. The fonts and players are the test's own
 * (fake/quick_chat). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "gdl_net.h"
#include "gdl_platform.h"
#include "mb/mb_font.h"
#include "mb/pb_modules.h"
#include "shared/player.h"

static int failures;

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #x);                                      \
        }                                                                                                              \
    } while (0)

/* The words on the screen, a "|" between lines. */
#define SHOWS(want) shows(__LINE__, want)

void gdl_quick_chat_install(void);
void gdl_quick_chat_draw(void);
void MBBlitScaleSize(struct blitinst *blit, float scalex, float scaley);
void DrawBlit(struct blitinst *blit);

/* ---- the game's side ---- */

static uint64_t clock_ms;
static int in_session = 1;
void (*gdl_net_chat_hook)(int port, int phrase);
void (*gdl_net_player_hook)(int port, int what); /* who left or came: test_who_lines.c */

const char *gdl_net_player_words(int what)
{
    (void)what;
    return NULL;
}

uint64_t gdl_clock_us(void)
{
    return clock_ms * 1000u + 999u;
}

int gdl_net_active(void)
{
    return in_session;
}

const char *gdl_net_chat_phrase(int phrase)
{
    static const char *const words[] = {"Need food!", "Over here", "Wait for me", "Ready", "Good game"};

    return phrase >= 0 && phrase < 5 ? words[phrase] : NULL;
}

#define FONT 3
#define LETTERS 128
#define SPACE 9    /* the font's space, at its full size */
#define HEIGHT 21  /* and its height */
#define TEX 5000u  /* a letter's picture is this and its code */

int OPTMENU_FONT = FONT;
int mbfont_space[0x23];
int font_count = FONT + 1;
struct Font *fonts[0x23];
unsigned int player_pal[4] = {0xFFFF80, 0x87CEEB, 0xFFC0E0, 0x80FF80}; /* yellow, blue, pink, green */
struct player players[4];
static struct blitinst_letter letters[256]; /* past LETTERS is other memory: a letter from there shows as "?" */
static struct Font font = {HEIGHT, letters, LETTERS, 0};
static PBGLOBAL_BLIT screen = {1.0f, 1.0f};
static PBGLOBAL globals = {&screen};
PBGLOBAL *pbg = &globals;

/* Letters aren't all as wide as each other. */
static int width_of(int c)
{
    return c <= ' ' ? 0 : c == 'i' || c == 'l' || c == '!' ? 6 : 12 + c % 5;
}

/* The font's letter at half size, as the game's own does it. */
void MBBlitScaleSize(struct blitinst *blit, float scalex, float scaley)
{
    struct blitinst_letter *b = (struct blitinst_letter *)blit;

    CHECK(scalex == 0.5f && scaley == 0.5f);
    b->width = (unsigned short)(b->width * scalex + 0.5f);
    b->height = (unsigned short)(b->height * scaley + 0.5f);
}

/* ---- what is on the screen ---- */

static struct {
    int c, x, y, w, h;
    unsigned int rgb, alpha;
} drawn[400];
static int ndrawn;

void DrawBlit(struct blitinst *blit)
{
    const struct blitinst_letter *b = (const struct blitinst_letter *)blit;

    CHECK(ndrawn < 400);
    if (ndrawn == 400)
        return;
    drawn[ndrawn].c = (int)(b->tex_idx - TEX);
    drawn[ndrawn].x = b->x;
    drawn[ndrawn].y = b->y;
    drawn[ndrawn].w = b->width;
    drawn[ndrawn].h = b->height;
    drawn[ndrawn].rgb = b->argb[0] & 0xFFFFFFu;
    drawn[ndrawn].alpha = b->argb[0] >> 24;
    ndrawn++;
}

/* A colour as the game's text has it: each part halved, and one more. */
static unsigned int text(unsigned int rgb)
{
    unsigned int r = (rgb >> 16 & 255) / 2 + 1, g = (rgb >> 8 & 255) / 2 + 1, b = (rgb & 255) / 2 + 1;

    return r << 16 | g << 8 | b;
}

#define WHITE 0xFFFFFFu
#define SHADOW 0u

/* The words drawn in one colour (or all but the shadow: colour 1), left to
 * right and from the top; a gap is a space. */
static const char *words(unsigned int rgb)
{
    static char out[400];
    size_t n = 0;
    int last = -1;

    out[0] = 0;
    for (int i = 0; i < ndrawn; i++) {
        if (rgb == 1 ? drawn[i].rgb == text(SHADOW) : drawn[i].rgb != text(rgb))
            continue;
        if (last >= 0 && drawn[i].y != drawn[last].y)
            out[n++] = '|';
        else if (last >= 0 && drawn[i].x > drawn[last].x + drawn[last].w + 1)
            out[n++] = ' ';
        out[n++] = (char)drawn[i].c;
        last = i;
    }
    out[n] = 0;
    return out;
}

static void frame(void)
{
    ndrawn = 0;
    gdl_quick_chat_draw();
}

static void shows(int line, const char *want)
{
    const char *got;

    frame();
    got = words(1);
    if (!strcmp(got, want))
        return;
    failures++;
    fprintf(stderr, "%s:%d: the screen says \"%s\", not \"%s\"\n", __FILE__, line, got, want);
}

/* Long after everything said so far. */
static void later(void)
{
    clock_ms += 100000;
    frame();
    CHECK(ndrawn == 0);
}

static void say(int port, int phrase)
{
    CHECK(gdl_net_chat_hook != NULL);
    if (gdl_net_chat_hook)
        gdl_net_chat_hook(port, phrase);
}

static void name(int port, const char *n, int color)
{
    /* The game's memory after an eight letter name isn't a zero. */
    memset(&players[port].save, 'x', sizeof players[port].save);
    for (int i = 0; i < 8; i++)
        players[port].save.name[i] = strlen(n) > (size_t)i ? n[i] : 0;
    players[port].plyr_color = color;
}

/* ---- */

/* Who said it, in their hero's colour (players pick any), and what. */
static void who_and_what(void)
{
    static const struct {
        int port, phrase;
        unsigned int color;
        const char *who, *what;
    } said[5] = {{0, 0, 0x87CEEB, "ANNA", "Need food!"},
                 {1, 1, 0x80FF80, "BO", "Over here"},
                 {2, 2, 0xFFFF80, "CHRIS", "Wait for me"},
                 {3, 3, 0xFFC0E0, "DEE", "Ready"},
                 {1, 4, 0x80FF80, "BO", "Good game"}};

    for (int i = 0; i < 5; i++) {
        char both[64];

        later();
        say(said[i].port, said[i].phrase);
        frame();
        CHECK(!strcmp(words(said[i].color), said[i].who));
        CHECK(!strcmp(words(WHITE), said[i].what));
        snprintf(both, sizeof both, "%s %s", said[i].who, said[i].what);
        CHECK(!strcmp(words(1), both));
        /* The same words dark behind it, to read over any floor. */
        CHECK(!strcmp(words(SHADOW), both));
    }
    /* Each dark letter is a pixel right of and below its own, and under it. */
    for (int i = 0; i < ndrawn; i++) {
        int under = 0;

        if (drawn[i].rgb == text(SHADOW))
            continue;
        for (int k = 0; k < i; k++)
            under += drawn[k].rgb == text(SHADOW) && drawn[k].c == drawn[i].c && drawn[k].x == drawn[i].x + 1 &&
                     drawn[k].y == drawn[i].y + 1;
        CHECK(under == 1);
        /* Letters come from the font: its size, halved. */
        CHECK(drawn[i].w == (width_of(drawn[i].c) + 1) / 2 && drawn[i].h == (HEIGHT + 1) / 2);
    }
    CHECK(drawn[0].x == 25 && drawn[0].y == 25);
    later();
}

/* 3.5 seconds, the last 0.6 of them fading. */
static void its_time(void)
{
    unsigned int before = 0x80;

    say(0, 3);
    for (int ms = 0; ms < 3500; ms += 10) {
        frame();
        CHECK(ndrawn == 2 * 9); /* "ANNA" and "Ready", twice */
        for (int i = 1; i < ndrawn; i++)
            CHECK(drawn[i].alpha == drawn[0].alpha);
        if (!ndrawn)
            break;
        CHECK(ms > 2900 ? drawn[0].alpha < 0x80 : drawn[0].alpha == 0x80);
        CHECK(drawn[0].alpha <= before);
        if (ms == 3200)
            CHECK(drawn[0].alpha == 0x40);
        before = drawn[0].alpha;
        clock_ms += 10;
    }
    CHECK(before < 8); /* nearly gone before it goes */
    SHOWS("");
}

/* Up to three, the newest at the bottom, each on a line of its own. */
static void several(void)
{
    int top, low;

    later();
    say(0, 0);
    clock_ms += 500;
    say(1, 1);
    SHOWS("ANNA Need food!|BO Over here");
    clock_ms += 500;
    say(0, 3); /* the same player again: both stay */
    SHOWS("ANNA Need food!|BO Over here|ANNA Ready");
    /* No line reaches into the next: the shadow of one ends above it. */
    top = low = -1;
    for (int i = 0; i < ndrawn; i++) {
        if (drawn[i].rgb == text(SHADOW) && drawn[i].y + drawn[i].h > low)
            low = drawn[i].y + drawn[i].h;
        if (drawn[i].rgb != text(SHADOW) && drawn[i].y != top) {
            CHECK(top < 0 || drawn[i].y > top);
            top = drawn[i].y;
        }
    }
    CHECK(low <= 24 + 3 * 15);
    for (int i = 0; i < ndrawn; i++)
        for (int k = 0; k < ndrawn; k++)
            if (drawn[k].y > drawn[i].y + 1)
                CHECK(drawn[k].y >= drawn[i].y + drawn[i].h);
    /* A fourth: the oldest goes. */
    clock_ms += 500;
    say(3, 4);
    SHOWS("BO Over here|ANNA Ready|DEE Good game");
    /* Each goes at its own time (said at 500, 1000 and 1500 ms), the rest
     * move up. */
    clock_ms += 2499; /* 3999 */
    SHOWS("BO Over here|ANNA Ready|DEE Good game");
    CHECK(ndrawn && drawn[0].alpha == 0 && drawn[ndrawn - 1].alpha == 0x80);
    clock_ms += 1; /* 4000 */
    SHOWS("ANNA Ready|DEE Good game");
    CHECK(ndrawn && drawn[0].y == 25);
    clock_ms += 500;
    SHOWS("DEE Good game");
    clock_ms += 499;
    SHOWS("DEE Good game");
    clock_ms += 1;
    SHOWS("");
}

/* Names as the game has them. */
static void names(void)
{
    later();
    name(2, "", 2); /* no hero loaded yet */
    say(2, 3);
    SHOWS("Player 3 Ready");
    CHECK(!strcmp(words(0xFFC0E0), "Player 3"));
    name(2, "VALKYRIE", 2); /* all eight letters, nothing of what follows */
    SHOWS("VALKYRIE Ready");
    name(2, "V\xC9\x7FL A", 2); /* letters the font doesn't have */
    letters[0x7F].blitw = 0;
    SHOWS("VL A Ready");
    letters[0x7F].blitw = (unsigned short)width_of(0x7F);
    name(2, "CHRIS", 7); /* no such colour: white, not what is after the four */
    SHOWS("CHRIS Ready");
    CHECK(!strcmp(words(WHITE), "CHRIS Ready"));
    name(2, "CHRIS", -1);
    SHOWS("CHRIS Ready");
    name(2, "CHRIS", 0);
}

/* From a newer version's console: a phrase or a player not known here. */
static void not_known(void)
{
    later();
    say(0, 5);
    say(0, -1);
    say(4, 0);
    say(-1, 0);
    SHOWS("");
    say(3, 3);
    say(0, 99);
    SHOWS("DEE Ready");
}

/* Times when there is nothing to draw with, or no game to draw over. */
static void nothing_to_draw_with(void)
{
    later();
    say(1, 0);
    in_session = 0;
    SHOWS("");
    in_session = 1;
    fonts[FONT] = NULL; /* a loading screen */
    SHOWS("");
    fonts[FONT] = &font;
    font.Letters = NULL;
    SHOWS("");
    font.Letters = letters;
    font_count = FONT;
    SHOWS("");
    font_count = FONT + 1;
    OPTMENU_FONT = -1;
    SHOWS("");
    OPTMENU_FONT = FONT;
    pbg = NULL;
    SHOWS("");
    pbg = &globals;
    globals.blit_p = NULL;
    SHOWS("");
    globals.blit_p = &screen;
    /* Its time isn't over: here it is. */
    SHOWS("BO Need food!");
    clock_ms += 3500;
    fonts[FONT] = NULL;
    SHOWS("");
    fonts[FONT] = &font;
    SHOWS("");
}

/* The session's clock isn't the one before it: a line said just before
 * doesn't stay until the new clock gets there. */
static void clock_set_back(void)
{
    later();
    say(1, 0);
    clock_ms -= 1000; /* a step: it stays, not faded */
    SHOWS("BO Need food!");
    CHECK(ndrawn && drawn[0].alpha == 0x80);
    clock_ms -= 50000;
    SHOWS("");
    clock_ms += 51000;
    SHOWS(""); /* gone for good */
}

/* A screen twice the size (the renderer scales the game's 512 x 384). */
static void a_larger_screen(void)
{
    int x[2];

    later();
    say(1, 3);
    frame();
    CHECK(ndrawn == 2 * 7);
    x[0] = drawn[0].x, x[1] = drawn[ndrawn - 1].x;
    screen.scale_x = 2.0f;
    screen.scale_y = 3.0f;
    frame();
    CHECK(ndrawn == 2 * 7);
    CHECK(ndrawn && drawn[0].x == 2 * x[0] && drawn[ndrawn - 1].x == 2 * x[1] && drawn[0].y == 3 * 25);
    screen.scale_x = screen.scale_y = 1.0f;
}

int main(void)
{
    for (int c = 0; c < 256; c++) {
        int is = c < LETTERS ? c : '?';

        letters[c].flags = 0xFFFFFFFFu; /* the letter's own flags aren't the line's */
        letters[c].tex_idx = TEX + (unsigned int)is;
        letters[c].width = letters[c].blitw = (unsigned short)width_of(is);
        letters[c].height = letters[c].blith = HEIGHT;
    }
    fonts[FONT] = &font;
    mbfont_space[FONT] = SPACE;
    name(0, "ANNA", 1);
    name(1, "BO", 3);
    name(2, "CHRIS", 0);
    name(3, "DEE", 2);
    gdl_quick_chat_install();
    who_and_what();
    its_time();
    several();
    names();
    not_known();
    nothing_to_draw_with();
    clock_set_back();
    a_larger_screen();
    if (failures) {
        fprintf(stderr, "quick_chat: %d check%s failed\n", failures, failures == 1 ? "" : "s");
        return 1;
    }
    printf("quick_chat: ok\n");
    return 0;
}
