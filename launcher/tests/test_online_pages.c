/* The online start screen's pages (ui_net.c) say what a player can act on:
 * the empty list of games names the button that opens the room settings in
 * the lobby, with the Xbox's names and the Switch's, and offers Quick join
 * only when there is a game; the words and numbers on a lobby card stay
 * inside it, each whole and none over another; and a failed update's long
 * text keeps its end, where the reason is.
 *
 * ui_net.c is included here with its text and frames going through the saw_
 * functions, which draw them and note where they went. */
#include "gdl_net.h"
#include "ui_font.h"
#include "ui_net.h"
#include "ui_notes.h"
#include "ui_scene.h"

#include <stdio.h>
#include <string.h>

#define DOT "  \xC2\xB7  "

static int failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            failures++;                                                           \
        }                                                                         \
    } while (0)

typedef struct Box {
    char s[240];
    float x0, y0, x1, y1;
    int pad; /* a button's letter */
} Box;

static Box text[120], frame[40];
static int ntext, nframe;

static void saw(Box *list, int *n, int max, const char *s, float x0, float y0, float x1, float y1)
{
    if (*n == max) {
        CHECK(!"the page draws more than this test keeps");
        return;
    }
    snprintf(list[*n].s, sizeof list[*n].s, "%s", s);
    list[*n].x0 = x0;
    list[*n].y0 = y0;
    list[*n].x1 = x1;
    list[*n].y1 = y1;
    list[*n].pad = 0;
    ++*n;
}

/* A line's letters reach from about 0.72 of its size over the baseline to
 * 0.2 under it. */
static float saw_text(UiCanvas *c, int face, float size, float x, float y, uint32_t color, const char *s)
{
    float end = ui_text(c, face, size, x, y, color, s);

    if (*s)
        saw(text, &ntext, (int)(sizeof text / sizeof *text), s, x, y - size * 0.72f, end, y + size * 0.2f);
    return end;
}

static void saw_center(UiCanvas *c, int face, float size, float x, float y, float w, float h, uint32_t color,
                       const char *s)
{
    ui_center_text(c, face, size, x, y, w, h, color, s);
    saw(text, &ntext, (int)(sizeof text / sizeof *text), s, x, y, x + w, y + h);
    text[ntext - 1].pad = 1;
}

static void saw_frame(UiCanvas *c, float x, float y, float w, float h, float r, float t, uint32_t color)
{
    ui_round_frame(c, x, y, w, h, r, t, color);
    saw(frame, &nframe, (int)(sizeof frame / sizeof *frame), "", x, y, x + w, y + h);
}

/* The picture behind the title: not looked at here. */
void ui_scene_draw(UiCanvas *c, float x, float y, float w, float h, double t)
{
    (void)t;
    ui_rect(c, x, y, w, h, UI_RGB(60, 80, 120));
}

#define ui_text saw_text
#define ui_center_text saw_center
#define ui_round_frame saw_frame
#include "../ui_net.c"
#undef ui_text
#undef ui_center_text
#undef ui_round_frame

static float scale = 1;

/* Words and places are the whole page's, however small the canvas is. */
static void draw(const UiNet *s)
{
    static uint32_t px[1];
    UiCanvas c;

    ntext = nframe = 0;
    ui_canvas_init(&c, px, 1, 1, scale);
    ui_net_draw(&c, s);
}

static int says(const char *part)
{
    int i;

    for (i = 0; i < ntext; i++)
        if (strstr(text[i].s, part))
            return 1;
    return 0;
}

/* The letter on the button with this label, 0 when it isn't offered. */
static char button(const char *label)
{
    int i;

    for (i = 1; i < ntext; i++)
        if (strcmp(text[i].s, label) == 0 && text[i - 1].pad)
            return text[i - 1].s[0];
    return 0;
}

static UiNet page(int which)
{
    UiNet s;

    memset(&s, 0, sizeof s);
    s.page = which;
    s.online = 1;
    s.sel_player = -1;
    s.server = "example.com";
    s.where = "K7QX2M";
    s.stage = GDL_NET_WAITING;
    return s;
}

/* ---- the empty list ---- */

static void empty_list(void)
{
    int sw;

    for (sw = 0; sw < 2; sw++) {
        UiNet room = page(UI_NET_LOBBY), list = page(UI_NET_FIND);
        char want[32];

        room.mode = room.players = room.you = 1;
        room.switch_buttons = list.switch_buttons = sw;
        draw(&room);
        CHECK(button("Room settings") == (sw ? 'Y' : 'X'));
        snprintf(want, sizeof want, "room settings (%c)", button("Room settings"));
        list.find_state = GDL_NET_BROWSE_LISTED;
        draw(&list);
        CHECK(says("No public games right now"));
        CHECK(says(want));
        CHECK(!button("Join") && !button("Quick join")); /* nothing to join */
        CHECK(button("Refresh") && button("Back"));
        list.find_n = list.find_total = 1;
        snprintf(list.find[0].name, sizeof list.find[0].name, "Iron Keep 27");
        list.find[0].players = 1;
        list.find[0].max_players = 4;
        draw(&list);
        CHECK(button("Join") == (sw ? 'B' : 'A'));
        CHECK(button("Quick join") == (sw ? 'X' : 'Y'));
    }
}

/* ---- the lobby's cards ---- */

/* What player n's card says under its name, "|" between its lines; every
 * word on it is inside its frame and over no other. */
static const char *card(int n)
{
    static char out[400];
    const Box *f = NULL, *was = NULL;
    char name[16];
    int i, k;

    snprintf(name, sizeof name, "Player %d", n);
    out[0] = 0;
    for (i = 0; i < ntext && !f; i++)
        for (k = 0; k < nframe && !f && strcmp(text[i].s, name) == 0; k++)
            if (text[i].x0 > frame[k].x0 && text[i].x0 < frame[k].x1 && text[i].y0 > frame[k].y0 &&
                text[i].y0 < frame[k].y1)
                f = &frame[k];
    for (i = 0; f && i < ntext; i++) {
        const Box *t = &text[i];
        if (t->x0 < f->x0 || t->x0 >= f->x1 || t->y0 < f->y0 || t->y0 >= f->y1)
            continue;
        if (t->x1 > f->x1 - 2 || t->y1 > f->y1 - 1) {
            fprintf(stderr, "CHECK failed: \"%s\" runs out of %s's card\n", t->s, name);
            failures++;
        }
        for (k = 0; k < i; k++)
            if (t->x0 < text[k].x1 - 0.01f && text[k].x0 < t->x1 - 0.01f && t->y0 < text[k].y1 && text[k].y0 < t->y1) {
                fprintf(stderr, "CHECK failed: \"%s\" is drawn over \"%s\"\n", t->s, text[k].s);
                failures++;
            }
        if (strcmp(t->s, name) == 0)
            continue;
        snprintf(out + strlen(out), sizeof out - strlen(out), "%s%s", was && was->y0 != t->y0 ? "|" : "", t->s);
        was = t;
    }
    return out;
}

static void card_is(int line, int n, const char *want)
{
    const char *got = card(n);

    if (strcmp(got, want) != 0) {
        fprintf(stderr, "%s:%d: CHECK failed: card %d says \"%s\", not \"%s\"\n", __FILE__, line, n, got, want);
        failures++;
    }
}

#define CARD_IS(n, want) card_is(__LINE__, n, want)

/* A full room, everyone linked directly; nobody ready. */
static UiNet full_room(int you)
{
    UiNet s = page(UI_NET_LOBBY);
    int i, k;

    s.mode = you == 1 ? 1 : 2;
    s.you = you;
    s.players = 4;
    s.in_mask = 0xF;
    s.ready_mask = 1;
    s.mesh = 1;
    for (i = 0; i < 4; i++) {
        s.path[i] = GDL_NET_PATH_DIRECT;
        s.ping[i] = s.loss[i] = -1;
        for (k = 0; k < 4; k++)
            s.mesh_ping[i][k] = -1;
    }
    return s;
}

static void cards(void)
{
    static const int times[4] = {7, 96, 250, 65533}; /* the last is about the most a packet carries */
    UiNet s = full_room(2);
    int you, path, n, i, k;

    /* The kind of link beside the rest, or below where it has no room. */
    s.path[2] = GDL_NET_PATH_RELAYED;
    draw(&s);
    CARD_IS(1, "Host");
    CARD_IS(2, "You" DOT "Not ready" DOT "Direct");
    CARD_IS(3, "Not ready" DOT "Relayed");
    s.path[1] = GDL_NET_PATH_TRYING;
    draw(&s);
    CARD_IS(2, "You" DOT "Not ready|connecting");
    /* Details: the numbers, then the links between the joiners. */
    s = full_room(2);
    s.details = 1;
    s.ping[1] = 96;
    s.loss[1] = 4;
    s.ping[2] = 23;
    s.mesh_ping[1][2] = 114;
    s.mesh_ping[1][3] = 138;
    s.mesh_ping[2][1] = 114;
    s.mesh_ping[2][3] = -2;
    draw(&s);
    CARD_IS(1, "Host");
    CARD_IS(2, "You" DOT "Not ready|96 ms" DOT "4% loss|P3 114 ms  P4 138 ms");
    CARD_IS(3, "Not ready|23 ms|P2 114 ms  P4 via host");
    CARD_IS(4, "Not ready|Direct|P2 \xE2\x80\xA6  P3 \xE2\x80\xA6");
    /* Any numbers, on the host's screen and a joiner's. */
    for (you = 1; you <= 2; you++)
        for (path = GDL_NET_PATH_TRYING; path <= GDL_NET_PATH_LAN; path++)
            for (n = 0; n < 4; n++) {
                s = full_room(you);
                s.online = path != GDL_NET_PATH_LAN;
                for (i = 1; i < 4; i++) {
                    s.path[i] = path;
                    s.ping[i] = times[n];
                    s.loss[i] = i == 1 ? 100 : i;
                    for (k = 1; k < 4; k++)
                        s.mesh_ping[i][k] = times[n];
                }
                s.ready_mask = n % 2 ? 0xF : 1;
                for (s.details = 0; s.details < 2; s.details++) {
                    draw(&s);
                    for (i = 1; i <= 4; i++)
                        card(i);
                }
            }
}

/* ---- an update that failed ---- */

static void failed_update(void)
{
    UiNet s = page(UI_NET_UPDATE);
    int i;

    s.update_step = UI_NET_UPD_FAILED;
    s.update_version = "0.9.9";
    s.update_note = "https://downloads.example.com/releases/assets/0123456789abcdef0123456789abcdef/gdl.nro"
                    "?signature=0123456789abcdef0123456789abcdef&name=gdl.nro: the server said 403";
    draw(&s);
    CHECK(says("https://downloads.example.com/"));
    CHECK(says("..."));
    CHECK(says("the server said 403"));
    for (i = 0; i < ntext; i++)
        CHECK(text[i].x1 <= UI_NET_W);
}

int main(void)
{
    static const float scales[3] = {1.0f, 4.0f / 3.0f, 2.0f}; /* 960x540, 1280x720, 1920x1080 */
    int i;

    if (ui_font_init() != 0) {
        fprintf(stderr, "CHECK failed: no fonts\n");
        return 1;
    }
    for (i = 0; i < 3; i++) {
        scale = scales[i];
        ui_font_flush();
        empty_list();
        cards();
        failed_update();
    }
    if (failures) {
        fprintf(stderr, "online_pages: %d checks failed\n", failures);
        return 1;
    }
    printf("online_pages: ok\n");
    return 0;
}
