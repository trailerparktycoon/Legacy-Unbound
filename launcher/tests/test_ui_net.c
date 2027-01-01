/* The online start screen's pages (ui_net.c), drawn as the game draws them
 * and read back: what each page tells the player about the state the game
 * gives it. The room code, who is in the lobby and ready, how many places
 * are open and who can start, what each button does with the Xbox's names
 * and the Switch's, the list of public games, why a game was refused or
 * ended, the update page and its notes, and the band over a waiting game.
 * Last, every page at each size the port draws it: no words off the screen
 * or over other words.
 *
 * ui_net.c and ui_notes.c are included here, with their drawing calls going
 * through the saw_ functions below: these call the real ones and note each
 * string and where it went, which the text log (GDL_UI_TEXTLOG) doesn't say.
 * Only the picture behind the title (ui_scene.c) is replaced. */
#include "lc_test.h"

#include "net_wire.h"
#include "ui_font.h"
#include "ui_net.h"
#include "ui_notes.h"
#include "ui_scene.h"

#define DOT "  \xC2\xB7  "

/* ---- what a page drew, and where ---- */

typedef struct Drawn {
    char s[480];
    float x0, y0, x1, y1; /* the letters' box, in the page's units */
    uint32_t color;
    int pad; /* a button's letter, in its circle */
} Drawn;

typedef struct Frame {
    float x, y, w, h, line;
} Frame;

static Drawn drawn[400];
static Frame frames[100];
static Drawn bars[40]; /* the signals' bars, no words */
static int ndrawn, nframes, nbars;

static void saw(float x0, float y0, float x1, float y1, uint32_t color, const char *s)
{
    Drawn *d = &drawn[ndrawn];

    if (!*s)
        return;
    if (ndrawn + 1 >= (int)(sizeof drawn / sizeof *drawn)) {
        CHECK(!"the page draws more strings than this test keeps");
        return;
    }
    ndrawn++;
    snprintf(d->s, sizeof d->s, "%s", s);
    d->x0 = x0;
    d->y0 = y0;
    d->x1 = x1;
    d->y1 = y1;
    d->color = color;
    d->pad = 0;
}

/* A line's letters reach from about 0.72 of its size over the baseline to
 * 0.2 under it. */
static float saw_text(UiCanvas *c, int face, float size, float x, float y, uint32_t color, const char *s)
{
    float end = ui_text(c, face, size, x, y, color, s);

    saw(x, y - size * 0.72f, end, y + size * 0.2f, color, s);
    return end;
}

static float saw_tracked(UiCanvas *c, int face, float size, float track, float x, float y, uint32_t color,
                         const char *s)
{
    float end = ui_text_tracked(c, face, size, track, x, y, color, s);

    saw(x, y - size * 0.72f, end - track, y + size * 0.2f, color, s);
    return end;
}

static float saw_wrap(UiCanvas *c, int face, float size, float x, float y, float w, float lh, uint32_t color,
                      const char *s)
{
    float used = ui_text_wrap(c, face, size, x, y, w, lh, color, s);

    saw(x, y - size * 0.72f, x + w, y + used - lh + size * 0.2f, color, s);
    return used;
}

/* A button's letter in its circle (3 units in: a circle has no corners), or
 * a room code's in its box. */
static void saw_center(UiCanvas *c, int face, float size, float x, float y, float w, float h, uint32_t color,
                       const char *s)
{
    float in = h < 40 ? 3.0f : 0;

    ui_center_text(c, face, size, x, y, w, h, color, s);
    saw(x + in, y + in, x + w - in, y + h - in, color, s);
    if (ndrawn > 0 && *s)
        drawn[ndrawn - 1].pad = h < 40;
}

static void saw_frame(UiCanvas *c, float x, float y, float w, float h, float r, float t, uint32_t color)
{
    ui_round_frame(c, x, y, w, h, r, t, color);
    if (nframes < (int)(sizeof frames / sizeof *frames)) {
        Frame f;
        f.x = x;
        f.y = y;
        f.w = w;
        f.h = h;
        f.line = t;
        frames[nframes++] = f;
    }
}

static void saw_round_rect(UiCanvas *c, float x, float y, float w, float h, float r, uint32_t color)
{
    ui_round_rect(c, x, y, w, h, r, color);
    if (w < 5 && nbars < (int)(sizeof bars / sizeof *bars)) {
        Drawn *d = &bars[nbars++];
        d->x0 = x;
        d->y0 = y;
        d->x1 = x + w;
        d->y1 = y + h;
        d->color = color;
    }
}

void ui_scene_draw(UiCanvas *c, float x, float y, float w, float h, double t)
{
    (void)t;
    ui_rect(c, x, y, w, h, UI_RGB(60, 80, 120));
}

#define ui_text saw_text
#define ui_text_tracked saw_tracked
#define ui_text_wrap saw_wrap
#define ui_center_text saw_center
#define ui_round_frame saw_frame
#define ui_round_rect saw_round_rect
#include "../ui_net.c"
#include "../ui_notes.c"
#undef ui_text
#undef ui_text_tracked
#undef ui_text_wrap
#undef ui_center_text
#undef ui_round_frame
#undef ui_round_rect

/* The page at a scale. One pixel of it is kept: the words and their places
 * are the whole page's. */
static void lay(const UiNet *s, float scale)
{
    static uint32_t dot[1];
    UiCanvas c;

    ndrawn = nframes = nbars = 0;
    ui_canvas_init(&c, dot, 1, 1, scale);
    ui_net_draw(&c, s);
}

/* Every string on the last page drawn, one space between two. */
static char words[64 * 1024];

static const char *read_words(void)
{
    size_t k = 0;
    int i;

    words[0] = 0;
    for (i = 0; i < ndrawn && k < sizeof words; i++)
        k += (size_t)snprintf(words + k, sizeof words - k, "%s%s", i ? " " : "", drawn[i].s);
    return words;
}

static const char *page(const UiNet *s)
{
    lay(s, 1.0f);
    return read_words();
}

static int says(const char *part)
{
    return strstr(words, part) != NULL;
}

/* On the last page drawn: the string that is exactly s (the last such, as
 * a title's shadow comes first), or NULL. */
static const Drawn *text(const char *s)
{
    int i;

    for (i = ndrawn - 1; i >= 0; i--)
        if (strcmp(drawn[i].s, s) == 0)
            return &drawn[i];
    return NULL;
}

/* The letter on the button with this label, 0 when there is none. */
static char button(const char *label)
{
    int i;

    for (i = 1; i < ndrawn; i++)
        if (drawn[i - 1].pad && strcmp(drawn[i].s, label) == 0)
            return drawn[i - 1].s[0];
    return 0;
}

/* The words on d's line from its own on, one space between two. */
static const char *line_of(const Drawn *d)
{
    static char out[4][1024];
    static int at;
    size_t k = 0;
    int i;

    at = (at + 1) % 4;
    out[at][0] = 0;
    for (i = 0; d && i < ndrawn; i++) {
        const Drawn *e = &drawn[i];
        if (e->y1 > d->y0 && e->y0 < d->y1 && e->x0 >= d->x0 && k < sizeof out[at])
            k += (size_t)snprintf(out[at] + k, sizeof out[at] - k, "%s%s", k ? " " : "", e->s);
    }
    return out[at];
}

/* The page's highlighted box, the one with a thicker line than any other:
 * its place in the order drawn, or -1. */
static int highlight(void)
{
    int i, best = 0, same = 0;

    for (i = 1; i < nframes; i++)
        if (frames[i].line > frames[best].line)
            best = i;
    for (i = 0; i < nframes; i++)
        same += frames[i].line == frames[best].line;
    return same == 1 ? best : -1;
}

static int in_frame(const Drawn *d, int i)
{
    return d && i >= 0 && i < nframes && d->x0 >= frames[i].x && d->x0 < frames[i].x + frames[i].w &&
           d->y0 >= frames[i].y && d->y1 <= frames[i].y + frames[i].h + 1;
}

/* The signal beside the string d, up to `right` of it: how many of its four
 * bars are lit, -1 with no signal there. */
static int signal_at(const Drawn *d, float right)
{
    int i, n = 0, lit = 0;

    for (i = 0; d && i < nbars; i++)
        if (bars[i].x0 > d->x0 && bars[i].x0 < d->x0 + right && bars[i].y0 < d->y1 && bars[i].y1 > d->y0) {
            n++;
            lit += bars[i].color != LINE;
        }
    return n == 4 ? lit : -1;
}

/* What player n's card says under its name, a line of the card after
 * another with "|" between. */
static const char *card(int n)
{
    static char out[4][512];
    static int at;
    char name[24];
    const Drawn *d, *next, *was = NULL;
    size_t k = 0;
    int i;

    at = (at + 1) % 4;
    out[at][0] = 0;
    snprintf(name, sizeof name, "Player %d", n);
    d = text(name);
    snprintf(name, sizeof name, "Player %d", n + 1);
    next = text(name);
    for (i = 0; d && i < ndrawn; i++) {
        const Drawn *e = &drawn[i];
        if (e->y0 <= d->y1 || e->y0 > d->y1 + 30 || e->x0 < d->x0 || (next && e->x0 >= next->x0))
            continue;
        if (k < sizeof out[at])
            k += (size_t)snprintf(out[at] + k, sizeof out[at] - k, "%s%s", was && was->y0 != e->y0 ? "|" : "",
                                  e->s);
        was = e;
    }
    return out[at];
}

/* ---- the states the game gives the pages ---- */

static UiNet state(int pg)
{
    UiNet s;

    memset(&s, 0, sizeof s);
    s.page = pg;
    s.t = 31.0;
    s.sel_player = -1;
    return s;
}

/* A lobby with players 1 to n in (net_screen.c's lobby_hook): mode 1 hosts,
 * 2 joined, as player `you`. */
static UiNet lobby_of(int mode, int online, int n, int you)
{
    UiNet s = state(UI_NET_LOBBY);
    int i, k;

    s.mode = mode;
    s.stage = GDL_NET_WAITING;
    s.players = n;
    s.you = you;
    s.online = online;
    s.where = online ? "K7QX2M" : "203.0.113.20";
    s.note = "";
    for (i = 0; i < 4; i++) {
        s.ping[i] = -1;
        s.loss[i] = -1;
        s.path[i] = online ? GDL_NET_PATH_DIRECT : GDL_NET_PATH_LAN;
        for (k = 0; k < 4; k++)
            s.mesh_ping[i][k] = -1;
    }
    s.in_mask = (1u << n) - 1;
    s.mesh = 1;
    s.room_known = 1;
    s.room_max = 4;
    s.room_difficulty = 1;
    snprintf(s.room_name, sizeof s.room_name, "Iron Keep 27");
    return s;
}

/* The ready joiners, as the lobby has them for a host and for a joiner. */
static void set_ready(UiNet *s, unsigned mask)
{
    s->ready_mask = mask;
    s->all_ready = ((mask | 1u) & s->in_mask) == s->in_mask;
    s->ready = s->mode == 2 && s->you > 0 && ((mask >> (s->you - 1)) & 1);
}

static UiNetGame *add_game(UiNet *s, const char *name, int players, int most, int ping)
{
    UiNetGame *g = &s->find[s->find_n++];

    memset(g, 0, sizeof *g);
    snprintf(g->code, sizeof g->code, "ABCDE%d", s->find_n % 10);
    snprintf(g->name, sizeof g->name, "%s", name);
    g->players = players;
    g->max_players = most;
    g->ping_ms = ping;
    s->find_total = s->find_n;
    return g;
}

static UiNet list_of(void)
{
    UiNet s = state(UI_NET_FIND);

    s.find_state = GDL_NET_BROWSE_LISTED;
    return s;
}

/* The button does this on the Xbox's pad, and the page names the Switch's
 * in the same place when it is told to: A and B change places, X and Y. */
static void check_button(UiNet s, const char *label, char xbox)
{
    char nintendo = xbox == 'A' ? 'B' : xbox == 'B' ? 'A' : xbox == 'X' ? 'Y' : 'X';

    s.switch_buttons = 0;
    page(&s);
    if (button(label) != xbox) {
        fprintf(stderr, "\"%s\" is on %c, not %c\n", label, button(label) ? button(label) : '-', xbox);
        CHECK(!"a button has the wrong letter");
    }
    s.switch_buttons = 1;
    page(&s);
    if (button(label) != nintendo) {
        fprintf(stderr, "\"%s\" is on the Switch's %c, not %c\n", label, button(label) ? button(label) : '-',
                nintendo);
        CHECK(!"a button has the wrong Switch letter");
    }
}

/* ---- the menu ---- */

static void menu_choices(void)
{
    static const struct {
        int item, online;
        const char *name, *help;
    } want[] = {
        {UI_NET_PLAY, 0, "Play", "One console, up to four players"},
        {UI_NET_HOST, 0, "Host a LAN game", "Other consoles on this network join you"},
        {UI_NET_JOIN, 0, "Join a LAN game", "Finds a host on this network"},
        {UI_NET_HOST_ONLINE, 1, "Host online", "friends join with its code"},
        {UI_NET_JOIN_ONLINE, 1, "Join online", "Type the host's room code"},
        {UI_NET_FIND_ONLINE, 1, "Find a game", "Join a public game"},
        {UI_NET_SAVES, 0, "Saves", "restore a backup"},
        {UI_NET_DISC, 0, "Game files", "Play from another disc image"},
        {UI_NET_SHOW_CONTROLS, 0, "Controls", "What each button does"},
    };
    UiNet s = state(UI_NET_MENU);
    int i, k;

    CHECK_INT(sizeof want / sizeof *want, UI_NET_ITEMS);
    s.server = "a.example";
    s.address = "auto";
    for (i = 0; i < UI_NET_ITEMS; i++) {
        s.sel = want[i].item;
        page(&s);
        CHECK(in_frame(text(want[i].name), highlight()));
        CHECK_HAS(line_of(text(want[i].name)), want[i].help);
    }
    /* Without a server the online ones say what is missing, and only they. */
    for (i = 0; i < 2 * UI_NET_ITEMS; i++) {
        s.server = i < UI_NET_ITEMS ? NULL : "";
        if (i % UI_NET_ITEMS == 0)
            page(&s);
        k = i % UI_NET_ITEMS;
        CHECK_INT(strstr(line_of(text(want[k].name)), "Needs the online server's address") != NULL,
                  want[k].online);
    }
    /* Join a LAN game says which host it goes to. */
    s.address = NULL;
    CHECK_HAS(page(&s), "Finds a host on this network");
    s.address = "203.0.113.30";
    CHECK_HAS(page(&s), "Joins the host at 203.0.113.30 ");
    CHECK(!says("Finds a host on this network"));
}

static void menu_extras(void)
{
    UiNet s = state(UI_NET_MENU);

    page(&s);
    CHECK(!says("Update available"));
    CHECK_INT(button("Report a problem"), 0);
    s.update_version = "0.9.9";
    s.report_hint = 1;
    s.sync_note = "Saves synced: this device's were newer.";
    page(&s);
    CHECK_HAS(line_of(text("Update available: v0.9.9")), "Update");
    CHECK_HAS(words, "Saves synced: this device's were newer.");
    check_button(s, "Update", 'Y');
    check_button(s, "Select", 'A');
    check_button(s, "Report a problem", 'X');
}

/* ---- the lobby ---- */

static void room_code(void)
{
    UiNet s = lobby_of(1, 1, 1, 1);
    const Drawn *d;

    CHECK_HAS(page(&s), "HOSTING ONLINE");
    CHECK_HAS(words, "ROOM CODE K7QX2M ");
    CHECK_HAS(words, "choose Join online and enter the room code");
    d = text("K7QX2M");
    CHECK(d && d->y1 - d->y0 > 30); /* to be read from the sofa */
    /* The server hasn't made the room: no code yet. */
    s.stage = GDL_NET_LOOKING;
    s.where = "";
    CHECK_HAS(page(&s), "Making a room");
    CHECK(!says("ROOM CODE"));
    CHECK(!says("(null)"));

    s = lobby_of(2, 1, 2, 2);
    CHECK_HAS(page(&s), "JOINING ONLINE");
    CHECK_HAS(words, "Room K7QX2M. You are player 2.");
    s.you = 0;
    s.stage = GDL_NET_JOINING;
    CHECK_HAS(page(&s), "Room K7QX2M on the online server.");
    CHECK(!says("You are player"));

    s = lobby_of(1, 0, 1, 1);
    CHECK_HAS(page(&s), "HOSTING A LAN GAME");
    CHECK_HAS(words, "This console is at 203.0.113.20.");
    CHECK(!says("ROOM CODE"));
    s.where = NULL;
    CHECK_HAS(page(&s), "This console is at an address not known yet.");
    s = lobby_of(2, 0, 3, 3);
    CHECK_HAS(page(&s), "JOINING A LAN GAME");
    CHECK_HAS(words, "You are player 3. The host is at 203.0.113.20.");
    s.stage = GDL_NET_LOOKING;
    s.you = 0;
    s.in_mask = 0;
    CHECK_HAS(page(&s), "Looking for a host");
    CHECK_HAS(words, "choose Host a LAN game");
}

static void copying_the_code(void)
{
    UiNet s = lobby_of(1, 1, 1, 1);

    page(&s);
    CHECK(!says("Ctrl+C")); /* the Switch has no clipboard */
    s.copy_hint = 1;
    CHECK_HAS(page(&s), "Ctrl+C copies the code");
    s.copy_link = 1;
    CHECK_HAS(page(&s), "Ctrl+C copies an invite link");
    s.toast = "Invite link copied";
    CHECK_HAS(page(&s), "Invite link copied");
    s.stage = GDL_NET_LOOKING;
    s.toast = NULL;
    page(&s);
    CHECK(!says("Ctrl+C")); /* there is no code yet */
    s = lobby_of(1, 0, 1, 1);
    s.copy_hint = s.copy_link = 1;
    page(&s);
    CHECK(!says("Ctrl+C"));
    s = lobby_of(2, 1, 2, 2);
    s.copy_hint = s.copy_link = 1;
    page(&s);
    CHECK(!says("Ctrl+C"));
}

static void who_is_in(void)
{
    UiNet s = lobby_of(1, 1, 3, 1);

    set_ready(&s, 1u << 2);
    s.path[2] = GDL_NET_PATH_RELAYED;
    page(&s);
    CHECK_STR(card(1), "You");
    CHECK_STR(card(2), "Not ready" DOT "Direct");
    CHECK_STR(card(3), "Ready" DOT "Relayed");
    CHECK_STR(card(4), "open");
    /* Player 2 leaves: its place opens, player 3 keeps its own. */
    s.in_mask = 1u | 1u << 2;
    s.players = 2;
    s.path[2] = GDL_NET_PATH_TRYING;
    page(&s);
    CHECK_STR(card(2), "open");
    CHECK_STR(card(3), "Ready" DOT "connecting");
    CHECK_STR(card(4), "open");
    /* The same room as player 3 sees it. */
    s = lobby_of(2, 1, 4, 3);
    set_ready(&s, 1u << 1);
    page(&s);
    CHECK_STR(card(1), "Host");
    CHECK_STR(card(2), "Ready" DOT "Direct");
    CHECK_STR(card(3), "You" DOT "Not ready" DOT "Direct");
    CHECK_STR(card(4), "Not ready" DOT "Direct");
    /* On a LAN there is one kind of link. */
    s = lobby_of(1, 0, 2, 1);
    page(&s);
    CHECK_STR(card(2), "Not ready" DOT "LAN");
    CHECK_STR(card(3), "open");
    CHECK_STR(card(4), "open");
    /* A joiner that hasn't the list of players yet knows the host and itself. */
    s = lobby_of(2, 1, 2, 3);
    s.in_mask = 0;
    page(&s);
    CHECK_STR(card(1), "Host");
    CHECK_STR(card(2), "open");
    CHECK_HAS(card(3), "You" DOT);
    CHECK_STR(card(4), "open");
}

/* Each card's signal is its own link's, and a worse link has fewer bars. */
static void signals(void)
{
    static const int ping[4] = {-1, 20, 100, -1};
    UiNet s = lobby_of(1, 1, 4, 1);
    UiNet list = list_of();
    char name[32];
    int i, ms;

    for (i = 0; i < 4; i++) {
        s.ping[i] = ping[i];
        s.bars[i] = netw_bars(ping[i], 0);
    }
    page(&s);
    CHECK_INT(signal_at(text("Player 1"), 200), -1);
    CHECK_INT(signal_at(text("Player 2"), 200), 4);
    CHECK_INT(signal_at(text("Player 3"), 200), 2);
    CHECK_INT(signal_at(text("Player 4"), 200), -1); /* not measured yet */
    /* The list's signals are the lobby's, for the same times. */
    for (i = 0; i < 5; i++) {
        snprintf(name, sizeof name, "Iron Keep %d", i + 1);
        add_game(&list, name, 1, 4, 0);
    }
    for (ms = 10; ms < 400; ms += 10) {
        for (i = 0; i < 5; i++)
            list.find[i].ping_ms = i == 1 ? ms : 0;
        page(&list);
        CHECK_INT(signal_at(text("Iron Keep 2"), 800), netw_bars(ms, 0));
        CHECK_INT(signal_at(text("Iron Keep 3"), 800), -1);
    }
}

static void details(void)
{
    UiNet s = lobby_of(1, 1, 4, 1);

    set_ready(&s, 0xE);
    s.details = 1;
    s.ping[1] = 23;
    s.loss[1] = 0;
    s.ping[2] = 96;
    s.mesh_ping[1][2] = s.mesh_ping[2][1] = 14;
    s.mesh_ping[1][3] = s.mesh_ping[3][1] = -2;
    page(&s);
    CHECK_STR(card(1), "You");
    CHECK_HAS(card(2), "Ready");
    CHECK_HAS(card(2), "23 ms" DOT "0% loss|P3 ");
    CHECK_HAS(card(2), "14 ms  P4 via host");
    CHECK_HAS(card(3), "96 ms|P2 "); /* its loss isn't known yet */
    CHECK_HAS(card(3), "14 ms  P4 \xE2\x80\xA6");
    CHECK_HAS(card(4), "Direct|P2 via host  P3 \xE2\x80\xA6");
    /* On a LAN each link is direct: only its time. Player 4 left. */
    s.online = 0;
    s.in_mask = 7;
    page(&s);
    CHECK_HAS(card(2), "23 ms" DOT "0% loss|P3 14 ms");
    CHECK_STR(card(4), "open");
}

/* The wait between a press and the game, as the game will start with it. */
static void input_delay(void)
{
    UiNet s = lobby_of(1, 1, 1, 1);

    s.delay = 3;
    s.delay_auto = 1;
    page(&s);
    CHECK(!says("Input delay")); /* nobody to measure yet */
    s.in_mask = 3;
    s.players = 2;
    CHECK_HAS(page(&s), "Input delay 3 frames (102 ms) for these pings");
    s.delay_auto = 0;
    CHECK_HAS(page(&s), "Input delay 3 frames (102 ms), as set in gdl.ini");
    s = lobby_of(2, 1, 2, 2);
    page(&s);
    CHECK(!says("Input delay")); /* not known yet */
}

/* The host's lobby with every line under the cards: each keeps clear of the
 * one before it, and the last of the buttons, circle and all (on a phone it
 * touched their tops). */
static void lines_under_cards(void)
{
    static const char note[] = "hosting online: room code K7QX2M (protocol 7); press START to begin once the "
                               "others are in";
    UiNet s = lobby_of(1, 1, 2, 1);
    float under = 0, delay = 0, top = UI_NET_H;
    int k;

    s.delay = 3;
    s.delay_auto = 1;
    s.note = note;
    page(&s);
    for (k = 0; k < ndrawn; k++) {
        if (!strcmp(drawn[k].s, note)) {
            under = drawn[k].y1;
            CHECK(drawn[k].y0 >= delay + 2);
        } else if (strstr(drawn[k].s, "Input delay")) {
            delay = drawn[k].y1;
        } else if (drawn[k].pad && drawn[k].y0 - 3 < top) { /* saw_center's 3 */
            top = drawn[k].y0 - 3;
        }
    }
    CHECK(delay > 0 && under > delay && top < UI_NET_H);
    CHECK(under + 4 <= top);
}

/* The host may start once everyone in is ready; a joiner never. */
static void who_can_start(void)
{
    UiNet s = lobby_of(1, 1, 1, 1);
    uint32_t dim;
    int lan;

    for (lan = 0; lan < 2; lan++) {
        s = lobby_of(1, !lan, 1, 1);
        CHECK_HAS(page(&s), "Nobody has joined yet.");
        CHECK(!text("START"));
        s = lobby_of(1, !lan, 3, 1);
        set_ready(&s, 1u << 1);
        CHECK_HAS(page(&s), "Waiting for everyone to be ready.");
        CHECK(!says("press START"));
        CHECK(text("START") != NULL);
        dim = text("START") ? text("START")->color : 0;
        set_ready(&s, 1u << 1 | 1u << 2);
        CHECK_HAS(page(&s), "Everyone is ready: press START (Enter) to begin.");
        CHECK(text("START") && text("START")->color != dim); /* lit, now that it works */
        s.switch_buttons = 1;
        CHECK_HAS(page(&s), "Everyone is ready: press + to begin.");
        CHECK_HAS(line_of(text("+")), "+ Start");
        CHECK(!says("START"));
        s.stage = GDL_NET_STARTING;
        CHECK_HAS(page(&s), "Sending your saves to the others.");
        CHECK(!text("+") && !button("Room settings") && !button("Remove player"));

        s = lobby_of(2, !lan, 3, 2);
        set_ready(&s, 1u << 2);
        CHECK_HAS(page(&s), "Press A when you're ready.");
        s.switch_buttons = 1;
        CHECK_HAS(page(&s), "Press B when you're ready.");
        check_button(s, "Ready", 'A');
        s.room_changed = 1;
        CHECK_HAS(page(&s), "The host changed the settings below: press B when you're ready.");
        s.switch_buttons = 0;
        CHECK_HAS(page(&s), "The host changed the settings below: press A when you're ready.");
        CHECK(!text("START"));
        s.room_changed = 0;
        set_ready(&s, 1u << 1 | 1u << 2);
        CHECK_HAS(page(&s), "You're ready. Waiting for the host to start.");
        CHECK(!text("START") && !says("when you're ready"));
        check_button(s, "Not ready", 'A');
        s.stage = GDL_NET_STARTING;
        CHECK_HAS(page(&s), "Getting the host's saves.");
        CHECK(!button("Not ready"));
    }
}

static void lobby_buttons(void)
{
    UiNet s = lobby_of(1, 1, 3, 1);

    check_button(s, "Room settings", 'X');
    check_button(s, "Leave", 'B');
    page(&s);
    CHECK_INT(button("Remove player"), 0); /* nobody picked */
    s.sel_player = 2;
    check_button(s, "Remove player", 'Y');
    /* The card picked is the player the question then names. */
    CHECK(in_frame(text("Player 3"), highlight()));
    s.kick_confirm = s.sel_player + 1;
    CHECK_HAS(page(&s), "Remove player 3?");
    CHECK_HAS(words, "can't join this room again");
    check_button(s, "Remove", 'A');
    check_button(s, "Cancel", 'B');
    CHECK_INT(button("Leave"), 0);

    s = lobby_of(2, 1, 3, 2);
    check_button(s, "Details", 'X');
    check_button(s, "Leave", 'B');
    s.details = 1;
    check_button(s, "Hide details", 'X');
    CHECK_INT(button("Room settings"), 0); /* the host's to change */
}

/* ---- the room's settings ---- */

static const char *const row_name[UI_NET_ROWS] = {
    [UI_NET_ROW_WHO] = "Who can join",      [UI_NET_ROW_PLAYERS] = "Players",
    [UI_NET_ROW_NEW] = "New players",       [UI_NET_ROW_DIFFICULTY] = "Difficulty",
    [UI_NET_ROW_SHOTS] = "Shots",           [UI_NET_ROW_NAME] = "Room name",
    [UI_NET_ROW_DETAILS] = "Card details",  [UI_NET_ROW_BEST] = "Best connection hosts",
};

/* The panel's line for a row, when it is picked or not. */
static const char *row_line(UiNet *s, int row, int picked)
{
    s->settings_open = 1;
    s->settings_row = picked ? row : row == UI_NET_ROW_PLAYERS ? UI_NET_ROW_NEW : UI_NET_ROW_PLAYERS;
    page(s);
    return line_of(text(row_name[row]));
}

static int has_row(const UiNet *s, int row)
{
    int rows[UI_NET_ROWS], n = ui_net_room_rows(s, rows), i, k = 0;

    CHECK(n > 0 && n <= UI_NET_ROWS);
    for (i = 0; i < n; i++)
        k += rows[i] == row;
    CHECK(k <= 1);
    return k;
}

static void settings_rows(void)
{
    UiNet s = lobby_of(1, 0, 2, 1);
    int rows[UI_NET_ROWS], n, i, k;

    /* On a LAN there is no list to be in, so no name for it. */
    s.room_listed = 1;
    CHECK(!has_row(&s, UI_NET_ROW_WHO) && !has_row(&s, UI_NET_ROW_NAME));
    s.online = 1;
    CHECK(has_row(&s, UI_NET_ROW_WHO) && has_row(&s, UI_NET_ROW_NAME));
    s.room_listed = 0;
    CHECK(has_row(&s, UI_NET_ROW_WHO) && !has_row(&s, UI_NET_ROW_NAME));
    /* The panel's rows are those, in that order (up and down go by it), and
     * the picked one alone has the arrows. */
    for (k = 0; k < 3; k++) {
        s.online = k > 0;
        s.room_listed = k > 1;
        s.settings_open = 1;
        n = ui_net_room_rows(&s, rows);
        for (i = 0; i < n; i++) {
            const Drawn *d, *arrow;
            s.settings_row = rows[i];
            page(&s);
            CHECK_HAS(words, "Room settings");
            d = text(row_name[rows[i]]);
            CHECK(d && (i == 0 || (text(row_name[rows[i - 1]]) && text(row_name[rows[i - 1]])->y1 <= d->y0)));
            arrow = text("<");
            if (rows[i] == UI_NET_ROW_NAME) {
                CHECK(!arrow);
                check_button(s, "New name", 'A');
            } else {
                CHECK(d && arrow && arrow->y0 < d->y1 && arrow->y1 > d->y0);
                CHECK_INT(button("New name"), 0);
            }
        }
        CHECK(has_row(&s, UI_NET_ROW_NAME) == (text("Room name") != NULL));
        CHECK(has_row(&s, UI_NET_ROW_WHO) == (text("Who can join") != NULL));
        check_button(s, "Done", 'B');
    }
}

/* Each setting as the host chose it, in the panel and in the lobby's line. */
static void settings_say(void)
{
    static const char *const difficulty[3] = {"Easy", "Medium", "Hard"};
    static const char *const shots[3] = {"Pass through", "Stun", "Hurt"};
    static const char *const shots_line[3] = {"shots pass through players", "shots stun players",
                                              "shots hurt players"};
    UiNet s = lobby_of(1, 1, 2, 1);
    char want[64];
    int i, p;

    for (p = 0; p < 2; p++) {
        s.room_listed = 0;
        CHECK_HAS(row_line(&s, UI_NET_ROW_WHO, p), "Friends with the room code");
        s.room_listed = 1;
        CHECK_HAS(row_line(&s, UI_NET_ROW_WHO, p), "Anyone");
        CHECK_HAS(row_line(&s, UI_NET_ROW_NAME, p), "Iron Keep 27");
        s.room_locked = 0;
        CHECK_HAS(row_line(&s, UI_NET_ROW_NEW, p), "Welcome");
        s.room_locked = 1;
        CHECK_HAS(row_line(&s, UI_NET_ROW_NEW, p), "Closed");
        s.room_best = 0;
        CHECK_HAS(row_line(&s, UI_NET_ROW_BEST, p), "Off");
        s.room_best = 1;
        CHECK_HAS(row_line(&s, UI_NET_ROW_BEST, p), "On: ");
        for (i = 0; i < 3; i++) {
            s.room_max = i + 2;
            s.room_difficulty = i;
            s.room_mp = i;
            snprintf(want, sizeof want, "Up to %d", i + 2);
            CHECK_HAS(row_line(&s, UI_NET_ROW_PLAYERS, p), want);
            CHECK_HAS(row_line(&s, UI_NET_ROW_DIFFICULTY, p), difficulty[i]);
            CHECK_HAS(row_line(&s, UI_NET_ROW_SHOTS, p), shots[i]);
        }
    }
    /* What a joiner agrees to. */
    s = lobby_of(2, 1, 2, 2);
    for (i = 0; i < 3; i++) {
        s.room_max = i + 2;
        s.room_difficulty = i;
        s.room_mp = i;
        s.room_locked = i == 1;
        s.room_listed = i == 2;
        CHECK_HAS(page(&s), difficulty[i]);
        CHECK_HAS(words, shots_line[i]);
        snprintf(want, sizeof want, "up to %d players", i + 2);
        CHECK_HAS(words, want);
        CHECK_HAS(words, i == 1 ? "closed to new players" : "open to new players");
        CHECK_HAS(words, i == 2 ? "listed as Iron Keep 27" : "code only");
    }
    s.online = 0;
    page(&s);
    CHECK(!says("listed as") && !says("code only"));
    /* Before the host has told them, nothing is made up. */
    s.room_known = 0;
    page(&s);
    CHECK(!says("new players") && !says("Hard"));
}

/* ---- typing a code ---- */

/* The letters in the six boxes, '.' where a box is empty. */
static const char *boxes(void)
{
    static char out[8];
    int i, k;

    memset(out, 0, sizeof out);
    for (i = 0; i < 6; i++) {
        out[i] = '.';
        for (k = 0; k < ndrawn; k++)
            if (!drawn[k].pad && in_frame(&drawn[k], i) && strlen(drawn[k].s) == 1)
                out[i] = drawn[k].s[0];
    }
    return out;
}

static void typing_a_code(void)
{
    UiNet s = state(UI_NET_CODE);
    int i;

    for (i = 0; i < 6; i++) {
        s.code_pos = i;
        page(&s);
        CHECK_INT(nframes, 6);
        CHECK_STR(boxes(), i == 0 ? "......" : i == 1 ? "K....." : i == 2 ? "K7...." : i == 3 ? "K7Q..." :
                           i == 4 ? "K7QX.." : "K7QX2.");
        CHECK_INT(highlight(), i); /* where the next letter goes */
        s.code[i] = "K7QX2M"[i];
    }
    page(&s);
    CHECK_STR(boxes(), "K7QX2M");
    s.code[2] = 0; /* one rubbed out: the others stay in their boxes */
    s.code_pos = 2;
    page(&s);
    CHECK_STR(boxes(), "K7.X2M");
    CHECK_INT(highlight(), 2);
    s.note = "No room with that code.";
    CHECK_HAS(page(&s), "No room with that code.");
    check_button(s, "Join", 'A');
    check_button(s, "Back", 'B');
}

/* ---- Find a game ---- */

static void find_rows(void)
{
    UiNet s = list_of();
    UiNetGame *g;

    add_game(&s, "Iron Keep 27", 1, 4, 0);
    g = add_game(&s, "Jade Mine 5", 2, 3, 84);
    g->difficulty = 1;
    g->mp_mode = 1;
    g = add_game(&s, "Rusty Gate 61", 3, 3, 1500);
    g->difficulty = 2;
    g->mp_mode = 2;
    g = add_game(&s, "Royal Camp 9", 2, 4, 30);
    g->locked = 1;
    g = add_game(&s, "Misty Peak 44", 4, 4, 30);
    g->in_game = 1;
    CHECK_HAS(page(&s), "5 public games");
    CHECK_STR(line_of(text("Iron Keep 27")),
              "Iron Keep 27 1 of 4 players" DOT "Easy" DOT "Shots pass through Open");
    CHECK_STR(line_of(text("Jade Mine 5")),
              "Jade Mine 5 2 of 3 players" DOT "Medium" DOT "Shots stun Open about 80 ms");
    CHECK_STR(line_of(text("Rusty Gate 61")),
              "Rusty Gate 61 3 of 3 players" DOT "Hard" DOT "Shots hurt Full over 1 s");
    CHECK_HAS(line_of(text("Royal Camp 9")), " Closed");
    CHECK_HAS(line_of(text("Misty Peak 44")), " In a game");
    CHECK(!says("up and down for the rest"));
    s.find_note = "That game is full.";
    CHECK_HAS(page(&s), "That game is full.");
    check_button(s, "Join", 'A');
    check_button(s, "Quick join", 'Y');
    check_button(s, "Refresh", 'X');
    check_button(s, "Back", 'B');
    s.find_n = s.find_total = 1;
    CHECK_HAS(page(&s), "1 public game ");
}

/* With more games than rows, the picked one is always there to see. */
static void find_scrolls(void)
{
    UiNet s = list_of();
    char name[32], want[64];
    int i, k;

    for (i = 0; i < UI_NET_FIND_MAX; i++) {
        snprintf(name, sizeof name, "Iron Keep %d", i + 1);
        add_game(&s, name, 1, 4, 0);
    }
    s.find_total = 63; /* on the server; the console has the first 40 */
    for (i = 0; i < UI_NET_FIND_MAX; i++) {
        int first = 0, last = 0;
        s.find_sel = i;
        page(&s);
        snprintf(name, sizeof name, "Iron Keep %d", i + 1);
        CHECK(in_frame(text(name), highlight()));
        for (k = 0; k < UI_NET_FIND_MAX; k++) {
            snprintf(name, sizeof name, "Iron Keep %d", k + 1);
            if (text(name)) {
                first = first ? first : k + 1;
                last = k + 1;
            }
        }
        CHECK_INT(nframes, last - first + 1);
        snprintf(want, sizeof want, "Games %d to %d of 63", first, last);
        CHECK_HAS(words, want);
    }
}

static void find_without_games(void)
{
    UiNet s = list_of();

    CHECK_HAS(page(&s), "No public games right now");
    CHECK_HAS(words, "Host online and choose Anyone");
    CHECK_INT(button("Join"), 0);
    check_button(s, "Refresh", 'X');
    s.find_state = GDL_NET_BROWSE_ASKING;
    CHECK_HAS(page(&s), "Asking the online server");
    CHECK(!says("No public games") && !button("Join") && !button("Quick join"));
    check_button(s, "Back", 'B');
    s.find_state = GDL_NET_BROWSE_FAILED;
    s.find_note = "The online server doesn't answer. Try again later.";
    CHECK_HAS(page(&s), "No list right now The online server doesn't answer. Try again later.");
    CHECK(!says("No public games") && !button("Join") && !button("Quick join"));
    check_button(s, "Refresh", 'X');
    check_button(s, "Back", 'B');
    s.find_note = NULL;
    CHECK_HAS(page(&s), "No list right now");
}

/* ---- a game that can't go on ---- */

static void refused_or_ended(void)
{
    int k;

    for (k = 0; k < 2; k++) {
        UiNet s = state(k ? UI_NET_ENDED : UI_NET_REFUSED);
        s.online = 1;
        s.end_back = 1;
        s.end_title = "The game is full";
        s.end_line = "The host already has as many players as its room takes.";
        CHECK_HAS(page(&s), "ONLINE GAME");
        CHECK_HAS(words, "The game is full The host already has as many players as its room takes. ");
        CHECK_HAS(words, "go back to the start screen");
        CHECK(!says("The game closes now"));
        check_button(s, "Back", 'A');
        /* Started straight into the session: there is no start screen. */
        s.end_back = 0;
        s.online = 0;
        CHECK_HAS(page(&s), "LAN GAME");
        CHECK_HAS(words, "The game closes now.");
        CHECK(!says("start screen"));
        check_button(s, "Quit", 'A');
        /* A reason this page doesn't know. */
        s.end_title = s.end_line = NULL;
        CHECK_HAS(page(&s), k ? "The game is over" : "The host didn't let this console in");
        CHECK(!says("(null)"));
    }
}

static void came_apart(void)
{
    UiNet s = state(UI_NET_DESYNC);

    s.desync_frame = 48213;
    s.online = 1;
    CHECK_HAS(page(&s), "The two games came apart");
    CHECK_HAS(words, "From frame 48213 ");
    CHECK_HAS(words, "host a new online game");
    CHECK(!says("A report")); /* none was written */
    s.online = 0;
    s.note = "C:/gdl/desync-48213.txt";
    CHECK_HAS(page(&s), "host a new LAN game");
    CHECK_HAS(words, "A report for fixing it was saved to: C:/gdl/desync-48213.txt");
    check_button(s, "Quit", 'A');
    /* A long folder is cut in its middle: the file's name can be read. */
    s.note = "C:/WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
             "/desync-48213.txt";
    CHECK_HAS(page(&s), " C:/WW");
    CHECK_HAS(words, "...");
    CHECK_HAS(words, "/desync-48213.txt ");
}

/* ---- the update page ---- */

static void update_steps(void)
{
    static const struct {
        double got;
        const char *said;
    } part[] = {{-1, " 0%"}, {0, " 0%"}, {0.506, " 51%"}, {1, " 100%"}, {7, " 100%"}};
    UiNet s = state(UI_NET_UPDATE);
    int i;

    s.update_version = "0.9.9";
    s.update_step = UI_NET_UPD_ASK;
    CHECK_HAS(page(&s), "Update to v0.9.9?");
    CHECK_HAS(words, "checked against the release's SHA256SUMS");
    CHECK_HAS(words, "saves and settings stay as they are.");
    CHECK(!says("WHAT'S NEW"));
    check_button(s, "Update", 'A');
    check_button(s, "Back", 'B');
#if !defined(__linux__) || defined(__SWITCH__)
    /* What happens after it: whether the player has to start it. */
    page(&s);
    CHECK(says("the game closes. Start the new version") && !says("starts again"));
    s.update_restarts = 1;
    page(&s);
    CHECK(says("the game starts again.") && !says("the game closes"));
    s.update_notes = "- One\n";
    page(&s);
    CHECK(says("the game starts again.") && !says("the game closes"));
    s.update_restarts = 0;
    page(&s);
    CHECK(says("the game closes.") && !says("starts again"));
#endif
    s.update_notes = "- One\n"; /* the steps after it don't show them */
    s.update_step = UI_NET_UPD_DOWNLOADING;
    for (i = 0; i < (int)(sizeof part / sizeof *part); i++) {
        s.update_frac = part[i].got;
        CHECK_HAS(page(&s), "Downloading v0.9.9");
        CHECK_HAS(words, part[i].said);
        CHECK(!button("Back") && !button("Update"));
    }
    s.update_step = UI_NET_UPD_FAILED;
    s.update_note = "gdl.nro doesn't match SHA256SUMS";
    CHECK_HAS(page(&s), "The update didn't finish Nothing was changed: this version stays.");
    CHECK_HAS(words, "gdl.nro doesn't match SHA256SUMS");
    check_button(s, "Back", 'B');
    s.update_step = UI_NET_UPD_NOTIFY;
    s.update_note = "https://example.com/releases/v0.9.9";
    CHECK_HAS(page(&s), "v0.9.9 is out");
    CHECK_HAS(words, "https://example.com/releases/v0.9.9");
    CHECK_INT(button("Update"), 0); /* it only tells */
    s.update_note = "https://example.com/WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW"
                    "/releases/v0.9.9";
    CHECK_HAS(page(&s), " https://example.com/WW"); /* a long one is cut in its middle */
    CHECK_HAS(words, "...");
    CHECK_HAS(words, "/v0.9.9 ");
    check_button(s, "Back", 'B');
    s.update_step = UI_NET_UPD_RESTART;
    s.update_note = "Updated. Close the Homebrew Menu and start the game again.";
    CHECK_HAS(page(&s), "Updated to v0.9.9");
    CHECK_HAS(words, "Updated. Close the Homebrew Menu and start the game again.");
    check_button(s, "Quit", 'A');
}

#define PW ((int)UI_NET_W)
#define PH ((int)UI_NET_H)
static uint32_t shot_a[PW * PH], shot_b[PW * PH];

/* The page's picture, and its words. */
static const char *shoot(uint32_t *px, const UiNet *s)
{
    UiCanvas c;

    ndrawn = nframes = nbars = 0;
    ui_canvas_init(&c, px, PW, PH, 1.0f);
    ui_net_draw(&c, s);
    return read_words();
}

/* The box around the pixels that differ between the two shots; 0 when none
 * does. */
static int differ(int *x0, int *y0, int *x1, int *y1)
{
    int x, y, n = 0;

    *x0 = PW;
    *y0 = PH;
    *x1 = *y1 = 0;
    for (y = 0; y < PH; y++)
        for (x = 0; x < PW; x++)
            if (shot_a[y * PW + x] != shot_b[y * PW + x]) {
                n++;
                *x0 = x < *x0 ? x : *x0;
                *y0 = y < *y0 ? y : *y0;
                *x1 = x + 1 > *x1 ? x + 1 : *x1;
                *y1 = y + 1 > *y1 ? y + 1 : *y1;
            }
    return n;
}

static void update_notes(void)
{
    static char notes[6000];
    UiNet s = state(UI_NET_UPDATE);
    UiCanvas c;
    float most;
    int x0, y0, x1, y1, i, box;
    size_t k = 0;

    ui_canvas_init(&c, shot_a, PW, PH, 1.0f);
    s.update_step = UI_NET_UPD_ASK;
    s.update_version = "0.9.9";
    CHECK(ui_net_update_scroll_max(&c, &s) == 0);
    s.update_notes = "";
    CHECK(ui_net_update_scroll_max(&c, &s) == 0);
    /* Two lines: all of them show, and nothing says to scroll. */
    s.update_notes = "- First change\n- Last change\n";
    CHECK(ui_net_update_scroll_max(&c, &s) == 0);
    CHECK_HAS(page(&s), "WHAT'S NEW IN V0.9.9");
    CHECK_HAS(words, "Update to v0.9.9?");
    CHECK_HAS(words, "First change Last change");
    CHECK(!says("Up and down scroll"));
    check_button(s, "Update", 'A');
    check_button(s, "Back", 'B');

    /* More than fits: the start first, the end at the most it scrolls. */
    k += (size_t)snprintf(notes + k, sizeof notes - k, "# Firstly\n");
    for (i = 0; i < 40; i++) {
        /* Each a letter longer than the last: some just fit a panel with no
         * scroll bar, and take a line more beside one. */
        k += (size_t)snprintf(notes + k, sizeof notes - k, "- **Change %d:** ", i);
        for (x0 = 0; x0 < 80 + i; x0++)
            notes[k++] = x0 % 6 == 5 ? ' ' : 'o';
        notes[k++] = '\n';
    }
    snprintf(notes + k, sizeof notes - k, "Lastly");
    s.update_notes = notes;
    most = ui_net_update_scroll_max(&c, &s);
    CHECK(most > 100);
    CHECK_HAS(shoot(shot_a, &s), "Firstly");
    CHECK(says("Up and down scroll the notes") && !says("Lastly"));
    s.update_scroll = most;
    CHECK_HAS(shoot(shot_b, &s), "Lastly");
    CHECK(!says("Firstly"));
    /* Scrolling moves the notes in their panel and nothing else. */
    box = nframes - 1;
    CHECK(box >= 0 && differ(&x0, &y0, &x1, &y1) > 0);
    CHECK(box >= 0 && x0 >= frames[box].x && y0 >= frames[box].y && x1 <= frames[box].x + frames[box].w &&
          y1 <= frames[box].y + frames[box].h);
    /* The end is the end: a unit less isn't there yet, more goes nowhere. */
    s.update_scroll = most - 1;
    shoot(shot_a, &s);
    CHECK(differ(&x0, &y0, &x1, &y1) > 0);
    s.update_scroll = most + 500;
    shoot(shot_a, &s);
    CHECK_INT(differ(&x0, &y0, &x1, &y1), 0);
}

/* ---- the band over a waiting game ---- */

static void waiting_band(void)
{
    enum { NW = (int)UI_NET_NOTICE_W, NH = (int)UI_NET_NOTICE_H };
    static uint32_t a[NW * NH], b[NW * NH];
    UiCanvas c, d;
    int i;

    ui_canvas_init(&c, a, NW, NH, 1.0f);
    ui_canvas_init(&d, b, NW, NH, 1.0f);
    ndrawn = 0;
    ui_net_notice(&c, "Waiting for player 2", "The connection was lost; it drops out after 20 s.", 1.5);
    CHECK_STR(read_words(), "Waiting for player 2 ... The connection was lost; it drops out after 20 s.");
    /* The next one on the same canvas leaves nothing of it. */
    ui_net_notice(&c, "Waiting for the host", "", 2.0);
    ui_net_notice(&d, "Waiting for the host", NULL, 2.0);
    CHECK(memcmp(a, b, sizeof a) == 0);
    /* The dots move while it waits. */
    ui_net_notice(&d, "Waiting for the host", NULL, 2.5);
    CHECK(memcmp(a, b, sizeof a) != 0);
    /* The longest the game says keeps off the band's edge. */
    ndrawn = 0;
    ui_net_notice(&c, "Putting the games back together", "Choosing a new host among the players left.", 1.5);
    CHECK(ndrawn == 3);
    for (i = 0; i < ndrawn; i++)
        CHECK(drawn[i].x0 > 0 && drawn[i].x1 < UI_NET_NOTICE_W - 10 && drawn[i].y0 > 0 &&
              drawn[i].y1 < UI_NET_NOTICE_H);
}

/* ---- every page at every size ---- */

/* The last page's words stay readable: each is on the screen, ends in the
 * box it starts in, is whole letters, and shares its place with no other.
 * With a panel open, its own: it covers the page under it, and is the last
 * box drawn. */
static void check_readable(const char *what, const char *panel)
{
    int i, k, from = 0;

    while (panel && from < ndrawn && strncmp(drawn[from].s, panel, strlen(panel)) != 0)
        from++;
    CHECK(from < ndrawn);
    for (i = from; i < ndrawn; i++) {
        const Drawn *d = &drawn[i];
        const unsigned char *u = (const unsigned char *)d->s;
        const char *wrong = NULL, *with = "";
        if (d->x0 < 0 || d->y0 < 0 || d->x1 > UI_NET_W || d->y1 > UI_NET_H)
            wrong = "leaves the screen";
        for (k = panel ? nframes - 1 : 0; k < nframes; k++)
            if (in_frame(d, k) ? d->x1 > frames[k].x + frames[k].w : panel != NULL)
                wrong = "runs out of its box";
        while (*u && !wrong) {
            int n = *u < 0x80 ? 1 : (*u & 0xE0) == 0xC0 ? 2 : (*u & 0xF0) == 0xE0 ? 3 :
                    (*u & 0xF8) == 0xF0 ? 4 : 0;
            for (k = 1; k < n; k++)
                n = (u[k] & 0xC0) == 0x80 ? n : 0;
            if (!n)
                wrong = "is cut inside a letter";
            u += n ? n : 1;
        }
        /* (A title is drawn over its own shadow.) */
        for (k = i + 1; k < ndrawn && !wrong; k++)
            if (drawn[k].x0 < d->x1 && drawn[k].x1 > d->x0 && drawn[k].y0 < d->y1 && drawn[k].y1 > d->y0 &&
                strcmp(drawn[k].s, d->s) != 0) {
                wrong = "is under";
                with = drawn[k].s;
            }
        if (wrong) {
            fprintf(stderr, "%s: \"%s\" (%.0f-%.0f, %.0f) %s %s\n", what, d->s, (double)d->x0, (double)d->x1,
                    (double)d->y1, wrong, with);
            CHECK(!"the page's words are readable");
        }
    }
}

/* The game draws the page at its window's own pixels (net_screen.c): here at
 * 960 x 540, 1280 x 720 and 1920 x 1080. With the Xbox's buttons and the Switch's. */
static void readable(const char *what, UiNet s)
{
    static const float scale[3] = {1.0f, 4.0f / 3.0f, 2.0f};
    int i, k;

    for (i = 0; i < 6; i++) {
        s.switch_buttons = i & 1;
        lay(&s, scale[i / 2]);
        for (k = 0; k < ndrawn; k++) { /* what the sentences say to press */
            CHECK(!strstr(drawn[k].s, i & 1 ? "ress A " : "ress B "));
            CHECK(!strstr(drawn[k].s, i & 1 ? "START" : "ress + "));
        }
        check_readable(what, s.settings_open ? "Room settings" : s.kick_confirm ? "Remove player " : NULL);
    }
}

/* n bytes at most, wider than any line has room for, every fourth a letter
 * of two bytes. */
static const char *long_text(const char *start, int n)
{
    static char out[4][400];
    static int at;
    size_t k;

    at = (at + 1) % 4;
    k = (size_t)snprintf(out[at], sizeof out[at], "%s", start);
    while ((int)k + 4 < n)
        k += (size_t)snprintf(out[at] + k, sizeof out[at] - k, "WW\xC3\x96");
    return out[at];
}

/* The widest name the game gives a room, from its own two lists of words. */
static const char *widest_room(void)
{
    static char widest[UI_NET_NAME_MAX];
    char name[UI_NET_NAME_MAX];
    uint32_t dot[1];
    UiCanvas c;
    unsigned a, b;

    ui_canvas_init(&c, dot, 1, 1, 1.0f);
    for (a = 0; a < NETW_NAME_WORDS; a++)
        for (b = 0; b < NETW_NAME_WORDS; b++) {
            netw_room_name(a, b, 87, name, sizeof name);
            if (ui_text_width(&c, UI_BOLD, 15, name) > ui_text_width(&c, UI_BOLD, 15, widest))
                memcpy(widest, name, sizeof widest);
        }
    CHECK(widest[0] != 0);
    return widest;
}

static void layouts(void)
{
    UiNet s = state(UI_NET_MENU), list;
    const char *widest = widest_room();
    int a, b, rows[UI_NET_ROWS], n;

    readable("menu, no server", s);
    s.server = "a.example";
    s.address = long_text("host", 150);
    s.report_hint = 1;
    s.sync_note = long_text("The other device's saves were newer: ", 280);
    s.update_version = "0.9.9";
    readable("menu", s);
    /* Cut, not dropped: the start is there, and that there is more. */
    page(&s);
    CHECK_HAS(line_of(text("Join a LAN game")), "Joins the host at hostWW");
    CHECK_HAS(line_of(text("Join a LAN game")), "...");
    CHECK_HAS(words, "The other device's saves were newer: WW");

    for (a = 0; a < 4; a++) {
        s = lobby_of(1, a & 1, 4, 1);
        set_ready(&s, a & 2 ? 0xE : 0);
        s.copy_hint = s.copy_link = 1;
        s.delay = 8;
        s.sel_player = 3;
        s.room_listed = s.room_locked = 1;
        snprintf(s.room_name, sizeof s.room_name, "%s", widest);
        if (a & 1) { /* the whole name, for friends to look for */
            CHECK_HAS(page(&s), "listed as ");
            CHECK_HAS(strstr(words, "listed as ") ? strstr(words, "listed as ") : "", widest);
        }
        s.note = long_text("player 2: ", 150);
        s.path[1] = GDL_NET_PATH_TRYING;
        readable("the host's lobby", s);
        s.toast = "Invite link copied";
        s.note = "";
        readable("the host's lobby, link copied", s);
        s.toast = NULL;
        s.details = a & 2 ? 1 : 0;
        s.ping[1] = s.ping[2] = s.ping[3] = 96;
        s.loss[1] = s.loss[2] = s.loss[3] = 1;
        s.mesh = 0;
        readable("the host's details", s);
        s.kick_confirm = 4;
        readable("the host's question", s);
        s.kick_confirm = 0;
        s.settings_open = 1;
        s.room_best = 1;
        n = ui_net_room_rows(&s, rows);
        for (b = 0; b < n; b++) {
            s.settings_row = rows[b];
            readable("room settings", s);
        }
        s = lobby_of(2, a & 1, 4, 4);
        set_ready(&s, a & 2 ? 0xE : 0);
        s.room_changed = 1;
        s.delay = 8;
        s.delay_auto = 1;
        readable("a joiner's lobby", s);
    }

    s = state(UI_NET_CODE);
    memcpy(s.code, "WWWWWW", 6);
    s.note = long_text("", 150);
    readable("the code page", s);

    list = list_of();
    for (a = 0; a < 12; a++)
        add_game(&list, widest, 4, 4, a == 1 ? 990 : 1500)->difficulty = 1;
    list.find[2].in_game = 1;
    list.find_note = "That game has started: try it again once it's back in its lobby.";
    readable("the list", list);
    list.find_sel = 11;
    readable("the list's end", list);
    list.find_n = 0;
    readable("an empty list", list);
    list.find_state = GDL_NET_BROWSE_FAILED;
    list.find_note = long_text("", 150);
    readable("no list", list);

    s = state(UI_NET_REFUSED);
    s.end_title = "The online server is out of date";
    s.end_line = "It needs an update before this version of the game can play online. Try again later.";
    readable("refused", s);
    s.page = UI_NET_ENDED;
    s.end_title = "The host ended the game";
    s.end_line = "The host is back in its lobby: choose Join online (room WWWWWW is filled in) to play again.";
    readable("ended", s);

    s = state(UI_NET_DESYNC);
    s.desync_frame = 4294967295u;
    s.note = long_text("C:", 190);
    readable("came apart", s);

    s = state(UI_NET_UPDATE);
    s.update_version = "0.10.12";
    for (a = 0; a < 2; a++) {
        s.update_restarts = a;
        s.update_step = UI_NET_UPD_ASK;
        s.update_notes = NULL;
        readable("the update", s);
        s.update_notes = "- One\n";
        readable("the update with notes", s);
    }
    s.update_note = long_text("https://", 190);
    s.update_step = UI_NET_UPD_DOWNLOADING;
    readable("downloading", s);
    s.update_step = UI_NET_UPD_NOTIFY;
    readable("a new version", s);
    s.update_step = UI_NET_UPD_FAILED;
    readable("a failed update", s);
    s.update_step = UI_NET_UPD_RESTART;
    s.update_note = "Updated to v0.10.12. The game closes now; start it again from Steam or the launcher.";
    readable("updated", s);
}

int main(int argc, char **argv)
{
    lt_begin(argc, argv, "ui_net");
    CHECK(ui_font_init() == 0);
    menu_choices();
    menu_extras();
    room_code();
    copying_the_code();
    who_is_in();
    signals();
    details();
    input_delay();
    lines_under_cards();
    who_can_start();
    lobby_buttons();
    settings_rows();
    settings_say();
    typing_a_code();
    find_rows();
    find_scrolls();
    find_without_games();
    refused_or_ended();
    came_apart();
    update_steps();
    update_notes();
    waiting_band();
    layouts();
    return lt_end("ui_net");
}
