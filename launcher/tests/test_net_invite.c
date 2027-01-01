/* The online host's Invite friends panel (ui_net.c), drawn as each platform
 * has it (docs/online.md, "Invite links"): the QR code read back from the
 * picture is the link's, with the white border a camera needs, at every
 * size the page is drawn at; and the words offer what the platform can do,
 * and nothing it can't. Run with GDL_UI_TEXTLOG=<file>, where the drawn
 * words go. */
#include "gdl_invite.h"
#include "gdl_report.h"
#include "ui_font.h"
#include "ui_net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINK GDL_INVITE_WEB "K7QX2M"
#define WHITE UI_RGB(255, 255, 255)
#define BLACK UI_RGB(0, 0, 0)

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

static uint32_t px[3840 * 2160];
static int w, h;
static char words[16384]; /* the last page's */

static void draw(const UiNet *s, int width)
{
    static long from;
    const char *path = getenv("GDL_UI_TEXTLOG");
    UiCanvas c;
    FILE *f;
    size_t n = 0;

    w = width;
    h = width * 9 / 16;
    ui_canvas_init(&c, px, w, h, (float)w / UI_NET_W);
    ui_net_draw(&c, s);
    f = path && *path ? fopen(path, "rb") : NULL;
    if (f) {
        fseek(f, from, SEEK_SET);
        n = fread(words, 1, sizeof words - 1, f);
        from += (long)n;
        fclose(f);
    }
    words[n] = 0;
    CHECK(n > 0 && n < sizeof words - 1);
}

static int says(const char *text)
{
    return strstr(words, text) != NULL;
}

/* An online host waiting for players, as net_screen.c fills it in. */
static UiNet host(int how)
{
    UiNet s;

    memset(&s, 0, sizeof s);
    s.t = 31.0;
    s.page = UI_NET_LOBBY;
    s.mode = 1;
    s.stage = 3; /* GDL_NET_WAITING */
    s.online = 1;
    s.players = 1;
    s.in_mask = 1;
    s.you = 1;
    s.where = "K7QX2M";
    s.room_known = 1;
    s.room_max = 4;
    s.sel_player = -1;
    s.invite_hint = 1;
    s.invite_how = how;
    s.copy_hint = s.copy_link = how == UI_NET_INVITE_COPY; /* the PC's */
    return s;
}

/* The drawn QR code against the encoder's own. */
static void qr_reads(const char *link)
{
    static unsigned char want[GDL_REPORT_QR_MAX * GDL_REPORT_QR_MAX];
    int n = gdl_report_qr(link, want), x0 = w, y0 = h, x1 = -1, y1 = -1, cell, wrong = 0;

    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (px[y * w + x] == WHITE) {
                x0 = x < x0 ? x : x0;
                y0 = y < y0 ? y : y0;
                x1 = x > x1 ? x : x1;
                y1 = y > y1 ? y : y1;
            }
    CHECK(n > 0 && x1 > x0);
    if (n <= 0 || x1 <= x0)
        return;
    CHECK(x1 - x0 == y1 - y0);
    cell = (x1 - x0 + 1) / (n + 8);
    CHECK(cell * (n + 8) == x1 - x0 + 1); /* whole pixels a module */
    CHECK(cell * (n + 8) * 2 > h);        /* over half the screen's height, for a camera across a room */
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            int mx = (x - x0) / cell - 4, my = (y - y0) / cell - 4;
            int dark = mx >= 0 && my >= 0 && mx < n && my < n && want[my * n + mx];
            wrong += px[y * w + x] != (dark ? BLACK : WHITE);
        }
    CHECK(wrong == 0);
}

static int white(void)
{
    int n = 0;

    for (int i = 0; i < w * h; i++)
        n += px[i] == WHITE;
    return n;
}

int main(void)
{
    static const int sizes[] = {960, 1280, 1920, 2560, 3840};
    UiNet s;

    CHECK(ui_font_init() == 0);

    /* The lobby: a button for it, and the keyboard's Ctrl+C where there is one. */
    s = host(UI_NET_INVITE_COPY);
    draw(&s, 960);
    CHECK(says("text RB\n") && says("Invite friends") && says("Ctrl+C copies an invite link"));
    CHECK(white() == 0);
    s.copy_link = 0; /* another server */
    draw(&s, 960);
    CHECK(says("Ctrl+C copies the code"));
    s = host(UI_NET_INVITE_SHOW);
    s.switch_buttons = 1;
    draw(&s, 960);
    CHECK(says("text R\n") && says("Invite friends") && !says("Ctrl+C"));
    s.invite_hint = 0;
    draw(&s, 960);
    CHECK(!says("Invite friends"));
    s = host(UI_NET_INVITE_COPY);
    s.mode = 2; /* a joiner */
    s.you = 2;
    draw(&s, 960);
    CHECK(!says("Invite friends") && !says("Ctrl+C"));

    for (int how = UI_NET_INVITE_SHOW; how <= UI_NET_INVITE_SHARE; how++)
        for (int k = 0; k < 3; k++) {
            s = host(how);
            s.invite_open = 1;
            ui_net_invite(&s, LINK);
            CHECK(s.qr_size > 0);
            draw(&s, sizes[k]);
            qr_reads(LINK);
            CHECK(says("text K7QX2M\n") && says("legacy-unbound.duckdns.org/join/K7QX2M") && says("1 of 4 players in"));
            CHECK(says("Copy link") == (how != UI_NET_INVITE_SHOW));
            CHECK(says("Share link") == (how == UI_NET_INVITE_SHARE));
            CHECK(says("Come back soon") == (how == UI_NET_INVITE_SHARE));
            CHECK(says("Scan this with your phone") == (how == UI_NET_INVITE_SHOW));
        }

    /* The next room's link replaces the last one's. */
    ui_net_invite(&s, GDL_INVITE_WEB "ABCDEF");
    draw(&s, 960);
    qr_reads(GDL_INVITE_WEB "ABCDEF");

    /* Another server has no invite page: the code alone. */
    for (int how = UI_NET_INVITE_COPY; how <= UI_NET_INVITE_SHARE; how++) {
        s = host(how);
        s.copy_link = 0;
        s.invite_open = 1;
        ui_net_invite(&s, LINK);
        ui_net_invite(&s, "");
        draw(&s, 960);
        CHECK(white() == 0 && !says("duckdns") && !says(" link\n"));
        CHECK(says("Copy code") && says("Share code") == (how == UI_NET_INVITE_SHARE));
    }

    /* Join online pastes with a button where there is a clipboard. */
    memset(&s, 0, sizeof s);
    s.page = UI_NET_CODE;
    draw(&s, 960);
    CHECK(says("text Join\n") && !says("Paste"));
    s.paste_hint = 1;
    draw(&s, 960);
    CHECK(says("text Y\n") && says("text Paste\n"));

    printf(failures ? "net_invite: %d failed\n" : "net_invite: ok\n", failures);
    return failures != 0;
}
