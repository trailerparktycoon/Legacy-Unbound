/* The start screen and LAN lobby (ui_net.h), in the launcher's theme: its
 * scene and title, three choices, and in the lobby the players gathered so
 * far and what the console is doing. */
#include "ui_net.h"

#include "gdl_report.h"
#include "ui_font.h"
#include "ui_notes.h"
#include "ui_scene.h"

#include <stdio.h>
#include <string.h>

/* The launcher's theme (launcher_gui.c). */
#define BG UI_RGB(18, 19, 28)
#define LINE UI_RGB(38, 40, 56)
#define CARD UI_RGB(27, 29, 42)
#define SEL UI_RGB(34, 37, 58)
#define TEXT UI_RGB(236, 230, 216)
#define TEXT2 UI_RGB(201, 195, 182)
#define MUTED UI_RGB(169, 163, 154)
#define DIM UI_RGB(120, 116, 110)
#define ACCENT UI_RGB(226, 178, 92)
#define ON_ACCENT UI_RGB(26, 20, 8)
#define GOOD UI_RGB(111, 207, 151)
#define TITLE UI_RGB(255, 248, 234)
#define EYEBROW UI_RGB(243, 226, 184)

#define HERO 250.0f /* the scene's height */
#define HERO_NOTES 110.0f /* the update page's and the Controls page's, to leave their lines room */
#define HERO_MENU 222.0f  /* the menu's, for its nine items */
#define X0 56.0f

/* include/gdl_net.h's lobby stages. */
enum { LOOKING = 1, JOINING, WAITING, STARTING };

/* The players' colours in the game (yellow, blue, red, green). */
static const uint32_t player_color[4] = {UI_RGB(230, 200, 40), UI_RGB(60, 110, 230), UI_RGB(220, 50, 50),
                                         UI_RGB(50, 190, 70)};

static float pad_button(UiCanvas *c, float x, float y, const char *letter, const char *label)
{
    ui_circle(c, x + 11, y - 5, 11, UI_RGB(52, 54, 62));
    ui_ring(c, x + 11, y - 5, 11, 1, UI_RGB(90, 93, 108));
    ui_center_text(c, UI_BOLD, 12, x, y - 16, 22, 22, TEXT, letter);
    return ui_text(c, UI_REGULAR, 13, x + 30, y, TEXT2, label) + 26;
}

/* A shoulder button: a rounded bar with its name in. */
static float pill_button(UiCanvas *c, float x, float y, const char *name, const char *label)
{
    ui_round_rect(c, x, y - 15, 30, 20, 6, UI_RGB(52, 54, 62));
    ui_round_frame(c, x, y - 15, 30, 20, 6, 1, UI_RGB(90, 93, 108));
    ui_center_text(c, UI_BOLD, 12, x, y - 16, 30, 22, TEXT, name);
    return ui_text(c, UI_REGULAR, 13, x + 38, y, TEXT2, label) + 26;
}

/* The scene and the title over it, hero units tall. */
static void title_h(UiCanvas *c, const char *eyebrow, double t, float hero)
{
    float size = 46, base = hero - 30;
    int k;

    ui_scene_draw(c, 0, 0, UI_NET_W, hero, t);
    ui_vgrad_rect(c, 0, hero - 130, UI_NET_W, 130, UI_RGBA(0, 0, 0, 0), UI_RGBA(6, 7, 12, 120));
    ui_rect(c, 0, hero, UI_NET_W, 1, LINE);
    for (k = 1; k <= 3; k++) {
        ui_text_tracked(c, UI_BOLD, 13, 3, X0 + 0.3f * k, base - size - 6 + k, UI_RGBA(0, 0, 0, 50), eyebrow);
        ui_text(c, UI_DISPLAY, size, X0 + 0.3f * k, base + k, UI_RGBA(0, 0, 0, 50), "Legacy Unbound");
    }
    ui_text_tracked(c, UI_BOLD, 13, 3, X0, base - size - 6, EYEBROW, eyebrow);
    ui_text(c, UI_DISPLAY, size, X0, base, TITLE, "Legacy Unbound");
}

static void title(UiCanvas *c, const char *eyebrow, double t)
{
    title_h(c, eyebrow, t, HERO);
}

static void menu(UiCanvas *c, const UiNet *s)
{
    static const char *const names[UI_NET_ITEMS] = {"Play",        "Host a LAN game", "Join a LAN game",
                                                    "Host online", "Join online",     "Find a game",
                                                    "Saves",       "Game files",      "Controls"};
    char join_help[160];
    const char *help[UI_NET_ITEMS];
    float y = HERO_MENU + 12, h = 26;
    int i, have_server = s->server && *s->server;

    help[UI_NET_PLAY] = "One console, up to four players on its own pads.";
    help[UI_NET_HOST] = "Other consoles on this network join you; start when they are in. Your saves are used.";
    if (!s->address || !*s->address || strcmp(s->address, "auto") == 0)
        snprintf(join_help, sizeof join_help, "Finds a host on this network and plays as the next player.");
    else
        snprintf(join_help, sizeof join_help, "Joins the host at %s (address under [net] in gdl.ini).", s->address);
    help[UI_NET_JOIN] = join_help;
    help[UI_NET_HOST_ONLINE] = have_server ? "Makes a room on the online server; friends join with its code."
                                           : "Needs the online server's address ([net] server in gdl.ini).";
    help[UI_NET_JOIN_ONLINE] = have_server ? "Type the host's room code and play through the online server."
                                           : "Needs the online server's address ([net] server in gdl.ini).";
    help[UI_NET_FIND_ONLINE] = have_server ? "Join a public game: hosts who chose Anyone in their room settings."
                                           : "Needs the online server's address ([net] server in gdl.ini).";
    help[UI_NET_SAVES] = "Move saves to another device with a code, sync or a file; restore a backup.";
    help[UI_NET_DISC] = "Play from another disc image, or a folder of the files extracted from your disc.";
    help[UI_NET_SHOW_CONTROLS] = "What each button does in the game.";
    title_h(c, "PLAY", s->t, HERO_MENU);
    for (i = 0; i < UI_NET_ITEMS; i++) {
        int on = s->sel == i, off = i >= UI_NET_HOST_ONLINE && i <= UI_NET_FIND_ONLINE && !have_server;
        char fit[200];
        float hx = X0 + 220;
        ui_round_rect(c, X0, y, UI_NET_W - 2 * X0, h, 10, on ? SEL : CARD);
        ui_round_frame(c, X0, y, UI_NET_W - 2 * X0, h, 10, on ? 2.5f : 1, on ? ACCENT : LINE);
        ui_text(c, UI_BOLD, 17, X0 + 20, y + 19, off ? DIM : on ? TITLE : TEXT, names[i]);
        ui_text(c, UI_REGULAR, 13, hx, y + 18, MUTED,
                ui_fit_end(c, UI_REGULAR, 13, UI_NET_W - X0 - hx - 16, help[i], fit, sizeof fit));
        y += h + 3;
    }
}

/* No controller yet, where the menu and the game need one (Android): over
 * the scene, under the update banner, until one is connected. */
static void no_pad_box(UiCanvas *c)
{
    static const char *const line = "Connect a controller, or use the device's own buttons.";
    float w = ui_text_width(c, UI_REGULAR, 15, line) + 36, h = 62, x = UI_NET_W - X0 - w, y = 84;

    ui_round_rect(c, x, y, w, h, 10, UI_RGBA(18, 19, 28, 235));
    ui_round_frame(c, x, y, w, h, 10, 2, ACCENT);
    ui_text(c, UI_BOLD, 17, x + 18, y + 26, TITLE, "No controller found");
    ui_text(c, UI_REGULAR, 15, x + 18, y + 48, TEXT, line);
}

/* A button or key by its name, as a key's cap; the x it ends at. */
static float key_cap(UiCanvas *c, float x, float y, float size, const char *name)
{
    float w = ui_text_width(c, UI_BOLD, size, name) + 14;

    ui_round_rect(c, x, y, w, 19, 5, UI_RGB(52, 54, 62));
    ui_round_frame(c, x, y, w, 19, 5, 1, UI_RGB(90, 93, 108));
    ui_center_text(c, UI_BOLD, size, x, y, w, 19, TEXT, name);
    return x + w;
}

/* A line's buttons or keys: smaller when long names don't fit w, past w
 * when that isn't enough, and cut only where they would pass most. Returns
 * the x they end at. */
static float key_caps(UiCanvas *c, float x, float y, float w, float most, const GdlControlsHelp *h)
{
    int i, word = *h->between != 0;
    float size = 14, sep = word ? ui_text_width(c, UI_REGULAR, 13, h->between) + 12 : 5;
    float seps = sep * (float)(h->n - 1), total, share;
    char fit[GDL_CONTROLS_HELP_NAME_MAX + 4];

    for (;; size -= 1) {
        for (total = seps, i = 0; i < h->n; i++)
            total += ui_text_width(c, UI_BOLD, size, h->name[i]) + 14;
        if (total <= w || size <= 12)
            break;
    }
    share = (most - seps) / (float)(h->n > 0 ? h->n : 1) - 14;
    for (i = 0; i < h->n; i++) {
        const char *name = total <= most ? h->name[i] : ui_fit_end(c, UI_BOLD, size, share, h->name[i], fit, sizeof fit);
        if (i && word)
            ui_text(c, UI_REGULAR, 13, x + 6, y + 14, MUTED, h->between);
        x = key_cap(c, i ? x + sep : x, y, size, name);
    }
    return x;
}

/* What each control does in the game, by the player's own buttons or keys. */
static void controls_page(UiCanvas *c, const UiNet *s, const char *ok, const char *back)
{
    float x = X0, y = HERO_NOTES + 12, h = 25, w = UI_NET_W - 2 * X0, col = 290;
    int i;

    title_h(c, "CONTROLS", s->t, HERO_NOTES);
    for (i = 0; i < s->controls_n; i++) {
        const GdlControlsHelp *line = &s->controls[i];
        float most = w - 24 - 16 - ui_text_width(c, UI_REGULAR, 15, line->what), end;
        ui_round_rect(c, X0, y, w, h, 8, CARD);
        end = key_caps(c, X0 + 12, y + 3, col - 28, most, line) + 16;
        ui_text(c, UI_REGULAR, 15, end > X0 + col ? end : X0 + col, y + 18, TEXT, line->what);
        y += h + 2;
    }
    ui_text(c, UI_REGULAR, 13, X0, HERO_NOTES + 12 + (h + 2) * GDL_CONTROLS_HELP_ROWS + 16, MUTED,
            s->controls_play ? "Choose Controls on the start screen to see this again. To change the buttons in the game: "
                               "Options, Controls, Buttons."
                             : "This is the game's default control style. To change the buttons in the game: Options, "
                               "Controls, Buttons.");
    y = UI_NET_H - 26;
    if (s->key_ok && s->key_back) {
        if (s->controls_play)
            x = ui_text(c, UI_REGULAR, 13, key_cap(c, x, y - 14, 13, s->key_ok) + 8, y, TEXT2, "Play") + 26;
        ui_text(c, UI_REGULAR, 13, key_cap(c, x, y - 14, 13, s->key_back) + 8, y, TEXT2, "Back");
        return;
    }
    if (s->controls_play)
        x = pad_button(c, x, y, ok, "Play");
    pad_button(c, x, y, back, "Back");
}

/* A link's signal: four bars rising left to right, `n` of them lit
 * (green at 3 and 4, amber at 2, red at 1). */
static void signal_bars(UiCanvas *c, float x, float y, int n)
{
    uint32_t on = n >= 3 ? GOOD : n == 2 ? ACCENT : UI_RGB(220, 80, 70);
    for (int k = 0; k < 4; k++) {
        float h = 5.0f + 4.0f * (float)k;
        ui_round_rect(c, x + k * 6.0f, y + 17 - h, 4, h, 1, k < n ? on : LINE);
    }
}

static const char *const room_row_label[UI_NET_ROWS] = {"Who can join", "Players",      "New players", "Difficulty",
                                                        "Shots",        "Room name",    "Card details",
                                                        "Best connection hosts"};

int ui_net_room_rows(const UiNet *s, int *rows)
{
    int n = 0;
    if (s->online)
        rows[n++] = UI_NET_ROW_WHO;
    rows[n++] = UI_NET_ROW_PLAYERS;
    rows[n++] = UI_NET_ROW_NEW;
    rows[n++] = UI_NET_ROW_DIFFICULTY;
    rows[n++] = UI_NET_ROW_SHOTS;
    if (s->online && s->room_listed)
        rows[n++] = UI_NET_ROW_NAME;
    rows[n++] = UI_NET_ROW_BEST;
    rows[n++] = UI_NET_ROW_DETAILS;
    return n;
}

/* A row's value, as the panel says it. */
static void room_row(const UiNet *s, int row, char *out, size_t n)
{
    static const char *const diff[3] = {"Easy", "Medium", "Hard"};
    static const char *const shots[3] = {"Pass through other players (the game's Normal)", "Stun other players",
                                         "Hurt other players"};
    switch (row) {
    case UI_NET_ROW_WHO:
        snprintf(out, n, "%s", s->room_listed ? "Anyone: listed in Find a game" : "Friends with the room code");
        break;
    case UI_NET_ROW_PLAYERS:
        snprintf(out, n, "Up to %d, you included", s->room_max);
        break;
    case UI_NET_ROW_NEW:
        snprintf(out, n, "%s", s->room_locked ? "Closed (players who left can come back)" : "Welcome");
        break;
    case UI_NET_ROW_DIFFICULTY:
        snprintf(out, n, "%s", diff[s->room_difficulty % 3]);
        break;
    case UI_NET_ROW_SHOTS:
        snprintf(out, n, "%s", shots[s->room_mp % 3]);
        break;
    case UI_NET_ROW_NAME:
        snprintf(out, n, "%s", s->room_name);
        break;
    case UI_NET_ROW_BEST:
        snprintf(out, n, "%s", s->room_best ? "On: the best-linked player hosts (moved at a level load)" : "Off");
        break;
    default:
        snprintf(out, n, "%s", s->details ? "Round trip and loss" : "Link and signal");
        break;
    }
}

/* The lobby's one line about the room's settings. */
static void room_summary(const UiNet *s, char *out, size_t n)
{
    static const char *const diff[3] = {"Easy", "Medium", "Hard"};
    static const char *const shots[3] = {"shots pass through players", "shots stun players", "shots hurt players"};
    snprintf(out, n, "%s  \xC2\xB7  %s  \xC2\xB7  up to %d players  \xC2\xB7  %s", diff[s->room_difficulty % 3],
             shots[s->room_mp % 3], s->room_max, s->room_locked ? "closed to new players" : "open to new players");
    if (s->online && s->room_listed)
        snprintf(out + strlen(out), n - strlen(out), "  \xC2\xB7  listed as %s", s->room_name);
    else if (s->online)
        snprintf(out + strlen(out), n - strlen(out), "  \xC2\xB7  code only");
}

void ui_net_invite(UiNet *s, const char *link)
{
    static unsigned char m[GDL_REPORT_QR_MAX * GDL_REPORT_QR_MAX];

    if (s->qr_size && !strcmp(s->invite_link, link))
        return;
    snprintf(s->invite_link, sizeof s->invite_link, "%s", link);
    s->qr_size = 0;
    if (*link) {
        int n = gdl_report_qr(link, m);
        if (n > 0 && n <= UI_NET_QR_MAX) {
            memcpy(s->qr, m, (size_t)n * n);
            s->qr_size = n;
        }
    }
}

/* What the host's or a joiner's lobby says to do next. */
static const char *lobby_what(const UiNet *s, const char *otherwise)
{
    if (s->stage == STARTING || s->stage == LOOKING)
        return otherwise;
    if (s->mode == 1) {
        if (s->players <= 1)
            return "Nobody has joined yet.";
        if (!s->all_ready)
            return "Waiting for everyone to be ready.";
        return s->switch_buttons ? "Everyone is ready: press + to begin." : "Everyone is ready: press START (Enter) to begin.";
    }
    if (s->stage != WAITING)
        return otherwise;
    if (s->ready)
        return "You're ready. Waiting for the host to start.";
    if (s->room_changed)
        return s->switch_buttons ? "The host changed the settings below: press B when you're ready."
                                 : "The host changed the settings below: press A when you're ready.";
    return s->switch_buttons ? "Press B when you're ready." : "Press A when you're ready.";
}

static void lobby(UiCanvas *c, const UiNet *s)
{
    char line[200];
    const char *head, *what;
    float y = HERO + 40, x;
    int i, dots = (int)(s->t * 2.0) % 4;
    char ell[4] = {0};

    for (i = 0; i < dots; i++)
        ell[i] = '.';
    title(c, s->online ? (s->mode == 1 ? "HOSTING ONLINE" : "JOINING ONLINE")
          : s->mode == 1 ? "HOSTING A LAN GAME" : "JOINING A LAN GAME",
          s->t);
    if (s->online && s->mode == 1) {
        head = s->stage == LOOKING ? "Making a room" : s->stage == STARTING ? "Starting" : "Waiting for players";
        if (s->stage == LOOKING)
            snprintf(line, sizeof line, "Asking the online server for a room.");
        else
            snprintf(line, sizeof line, "On the other consoles, choose Join online and enter the room code.");
        what = s->stage == LOOKING ? "" : s->stage == STARTING ? "Sending your saves to the others." :
               s->players > 1 ? (s->switch_buttons ? "Press + to begin with everyone who is in."
                                                   : "Press START (Enter) to begin with everyone who is in.") :
                                "Nobody has joined yet.";
    } else if (s->online) {
        head = s->stage == LOOKING ? "Finding the room" :
               s->stage == JOINING ? "Joining" :
               s->stage == STARTING ? "Starting" : "In the game";
        if (s->you)
            snprintf(line, sizeof line, "Room %s. You are player %d.", s->where && *s->where ? s->where : "?",
                     s->you);
        else
            snprintf(line, sizeof line, "Room %s on the online server.", s->where && *s->where ? s->where : "?");
        what = s->stage == STARTING ? "Getting the host's saves." :
               s->stage == WAITING ? "Waiting for the host to start." :
               s->again ? "The host left. Joining the game again." : "";
    } else if (s->mode == 1) {
        head = s->stage == STARTING ? "Starting" : "Waiting for players";
        snprintf(line, sizeof line, "This console is at %s. On the others, choose Join a LAN game.",
                 s->where && *s->where ? s->where : "an address not known yet");
        what = s->stage == STARTING ? "Sending your saves to the others." :
               s->players > 1 ? (s->switch_buttons ? "Press + to begin with everyone who is in."
                                                   : "Press START (Enter) to begin with everyone who is in.") :
                                "Nobody has joined yet.";
    } else {
        head = s->stage == LOOKING ? "Looking for a host" :
               s->stage == JOINING ? "Joining" :
               s->stage == STARTING ? "Starting" : "In the game";
        if (s->stage == LOOKING)
            snprintf(line, sizeof line, "On another console on this network, choose Host a LAN game.");
        else if (s->you)
            snprintf(line, sizeof line, "You are player %d. The host is at %s.", s->you,
                     s->where && *s->where ? s->where : "?");
        else if (s->again)
            snprintf(line, sizeof line, "Asking the other players who hosts the game now.");
        else
            snprintf(line, sizeof line, "The host is at %s.", s->where && *s->where ? s->where : "?");
        what = s->stage == STARTING ? "Getting the host's saves." :
               s->stage == WAITING ? "Waiting for the host to start." :
               s->again ? "The host left. Joining the game again." : "";
    }
    if (s->online && s->mode == 1 && s->stage != LOOKING && s->where && *s->where) {
        /* The room code, large, on the right: what the others type. */
        float cw = ui_text_width_tracked(c, UI_BOLD, 40, 6, s->where);
        float lw = ui_text_width_tracked(c, UI_BOLD, 12, 3, "ROOM CODE");
        float rx = UI_NET_W - X0 - (cw > lw ? cw : lw);
        ui_text_tracked(c, UI_BOLD, 12, 3, rx, y - 10, EYEBROW, "ROOM CODE");
        ui_text_tracked(c, UI_BOLD, 40, 6, rx, y + 32, ACCENT, s->where);
        if (s->copy_hint) {
            const char *t = s->copy_link ? "Ctrl+C copies an invite link" : "Ctrl+C copies the code";
            ui_text(c, UI_REGULAR, 13, UI_NET_W - X0 - ui_text_width(c, UI_REGULAR, 13, t), y + 54, MUTED, t);
        }
    }
    x = ui_text(c, UI_BOLD, 24, X0, y, TITLE, head);
    if (s->stage != WAITING || s->mode == 1)
        ui_text(c, UI_BOLD, 24, x, y, TITLE, ell);
    y += 30;
    ui_text(c, UI_REGULAR, 15, X0, y, TEXT2, line);
    y += 24;
    what = lobby_what(s, what);
    ui_text(c, UI_REGULAR, 15, X0, y,
            (s->mode == 1 && s->players > 1 && s->all_ready) || (s->mode == 2 && s->ready) ? GOOD : TEXT2, what);

    /* The players: who is in so far. */
    y += 26;
    for (i = 0; i < 4; i++) {
        float bx = X0 + i * 214.0f, bw = 200, bh = 70;
        /* The name's and the status's lines: closer in Details, for two more under them. */
        float ny = y + (s->details ? 24 : 30), sy = y + (s->details ? 38 : 50);
        int in = s->in_mask ? (s->in_mask >> i) & 1
                 : s->mode == 1 ? i < s->players : (s->you && (i == 0 || i == s->you - 1));
        int me = s->mode == 1 ? i == 0 : i == s->you - 1;
        int picked = s->mode == 1 && i == s->sel_player && in && i > 0;
        ui_round_rect(c, bx, y, bw, bh, 10, in ? SEL : CARD);
        ui_round_frame(c, bx, y, bw, bh, 10, picked ? 2.5f : 1, picked ? ACCENT : in ? player_color[i] : LINE);
        ui_circle(c, bx + 26, y + 35, 9, in ? player_color[i] : LINE);
        snprintf(line, sizeof line, "Player %d", i + 1);
        ui_text(c, UI_BOLD, 16, bx + 46, ny, in ? TEXT : DIM, line);
        if (in && i > 0 && s->bars[i] > 0)
            signal_bars(c, bx + bw - 34, y + 14, s->bars[i]);
        if (!in) {
            ui_text(c, UI_REGULAR, 12, bx + 46, sy, DIM, "open");
            continue;
        }
        {
            /* Who it is and, for a joiner, whether it is ready; then each
             * link's kind (online: direct or relayed through the server;
             * the host's cards show its link to each joiner, a joiner's
             * the host's to each), and in Details its raw round trip and
             * loss, on the line below. A kind too long for the rest of the
             * line goes below as well. */
            static const char *const paths[4] = {"connecting", "Direct", "Relayed", "LAN"};
            int p = s->path[i] >= 0 && s->path[i] <= 3 ? s->path[i] : 0;
            int ready = (s->ready_mask >> i) & 1;
            const char *who = me ? "You" : i == 0 ? "Host" : NULL;
            char tag[64] = "";
            if (i > 0 && s->details && s->ping[i] >= 0) {
                if (s->loss[i] >= 0)
                    snprintf(tag, sizeof tag, "%d ms  \xC2\xB7  %d%% loss", s->ping[i], s->loss[i]);
                else
                    snprintf(tag, sizeof tag, "%d ms", s->ping[i]);
            } else if (i > 0) {
                snprintf(tag, sizeof tag, "%s", paths[s->online ? (p == 3 ? 0 : p) : 3]);
            }
            if (i == 0)
                snprintf(line, sizeof line, "%s", who);
            else if (who)
                snprintf(line, sizeof line, "%s  \xC2\xB7  %s", who, ready ? "Ready" : "Not ready");
            else
                snprintf(line, sizeof line, "%s", ready ? "Ready" : "Not ready");
            {
                static const char dot[] = "  \xC2\xB7  ";
                float tx = ui_text(c, UI_REGULAR, 12, bx + 46, sy, i == 0 || ready ? GOOD : ACCENT, line), ty = sy;
                float w = ui_text_width(c, UI_REGULAR, 12, dot) + ui_text_width(c, UI_REGULAR, 12, tag);
                if (*tag) {
                    if (s->details || tx + w > bx + bw - 4) {
                        tx = bx + 46;
                        ty = sy + 13;
                    } else {
                        tx = ui_text(c, UI_REGULAR, 12, tx, ty, MUTED, dot);
                    }
                    ui_text(c, UI_REGULAR, 12, tx, ty, p == 1 && s->online && !s->details ? GOOD : MUTED, tag);
                }
            }
            if (i > 0 && s->details && s->mesh) {
                /* The mesh: this joiner's own links to the other joiners,
                 * "P3 14 ms" (online "P3 via host" where no direct path
                 * could be made). */
                char links[96] = "";
                for (int k = 1; k < 4; k++) {
                    int ms = s->mesh_ping[i][k];
                    size_t at = strlen(links);
                    if (k == i || !((s->in_mask >> k) & 1))
                        continue;
                    if (ms >= 0)
                        snprintf(links + at, sizeof links - at, "%sP%d %d ms", at ? "  " : "", k + 1, ms);
                    else
                        snprintf(links + at, sizeof links - at, "%sP%d %s", at ? "  " : "", k + 1,
                                 ms == -2 ? "via host" : "\xE2\x80\xA6");
                }
                if (*links)
                    ui_text(c, UI_REGULAR, 11, bx + 46, y + 64, DIM, links);
            }
        }
    }
    if (s->room_known) {
        /* The game everyone agrees to: the room's settings. */
        char fit[260];
        room_summary(s, line, sizeof line);
        ui_text(c, UI_REGULAR, 13, X0, y + 86, s->room_changed && !s->ready ? ACCENT : TEXT2,
                ui_fit_end(c, UI_REGULAR, 13, UI_NET_W - 2 * X0, line, fit, sizeof fit));
    }
    if (s->delay > 0 && (s->mode == 2 || s->players > 1)) {
        /* The delay the game starts with: picked from the pings (the
         * slowest player's) unless gdl.ini sets one. */
        snprintf(line, sizeof line, "Input delay %d frames (%d ms)%s", s->delay, s->delay * 34,
                 s->delay_auto ? s->stage == STARTING ? ", from the pings" : " for these pings" : ", as set in gdl.ini");
        ui_text(c, UI_REGULAR, 13, X0, y + 102, MUTED, line);
    }
    if (s->note && *s->note) {
        char fit[200];
        ui_text(c, UI_REGULAR, 12, X0, y + 118, DIM,
                ui_fit_end(c, UI_REGULAR, 12, UI_NET_W - 2 * X0, s->note, fit, sizeof fit));
    }
}

/* The settings panel over the host's lobby (X opens it): a row each, the
 * picked one framed, left and right change it. */
static void settings_panel(UiCanvas *c, const UiNet *s, const char *ok, const char *back, const char *xb)
{
    int rows[UI_NET_ROWS], n = ui_net_room_rows(s, rows), i;
    float pw = 640, rh = 34, ph = 96 + rh * n + 40, px = (UI_NET_W - pw) / 2, py = (UI_NET_H - ph) / 2, x;

    ui_rect(c, 0, 0, UI_NET_W, UI_NET_H, UI_RGBA(6, 7, 12, 170));
    ui_round_rect(c, px, py, pw, ph, 12, CARD);
    ui_round_frame(c, px, py, pw, ph, 12, 2, ACCENT);
    ui_text(c, UI_BOLD, 22, px + 24, py + 40, TITLE, "Room settings");
    ui_text(c, UI_REGULAR, 13, px + 24, py + 64, MUTED,
            "A change asks everyone to be ready again. They hold until the game starts.");
    for (i = 0; i < n; i++) {
        char v[200];
        float ry = py + 80 + rh * i;
        int on = rows[i] == s->settings_row;
        room_row(s, rows[i], v, sizeof v);
        if (on)
            ui_round_rect(c, px + 14, ry, pw - 28, rh - 4, 8, SEL);
        ui_text(c, UI_BOLD, 14, px + 28, ry + 21, on ? TITLE : TEXT, room_row_label[rows[i]]);
        if (on && rows[i] != UI_NET_ROW_NAME) {
            char fit[200];
            ui_text(c, UI_BOLD, 14, px + 220, ry + 21, ACCENT, "<");
            x = ui_text(c, UI_REGULAR, 14, px + 236, ry + 21, TITLE,
                        ui_fit_end(c, UI_REGULAR, 14, pw - 290, v, fit, sizeof fit));
            ui_text(c, UI_BOLD, 14, x + 8, ry + 21, ACCENT, ">");
        } else {
            ui_text(c, UI_REGULAR, 14, px + 236, ry + 21, on ? TITLE : TEXT2, v);
        }
    }
    x = px + 24;
    if (s->settings_row == UI_NET_ROW_NAME)
        x = pad_button(c, x, py + ph - 18, ok, "New name");
    else
        x = ui_text(c, UI_REGULAR, 13, x, py + ph - 18, TEXT2, "Left and right change it") + 26;
    x = pad_button(c, x, py + ph - 18, back, "Done");
    (void)xb;
}

/* The invite panel over the online host's lobby (the right shoulder button
 * opens it): the code, the link as a QR code for a phone's camera, and what
 * this device can do with the link. */
static void invite_panel(UiCanvas *c, const UiNet *s, const char *ok, const char *back, const char *yb)
{
    float pw = 760, ph = 356, px = (UI_NET_W - pw) / 2, py = (UI_NET_H - ph) / 2, x = px + 28, y = py + 44;
    float w = pw - 56, by = py + ph - 24;
    const char *say;
    char line[64];

    ui_rect(c, 0, 0, UI_NET_W, UI_NET_H, UI_RGBA(6, 7, 12, 170));
    ui_round_rect(c, px, py, pw, ph, 12, CARD);
    ui_round_frame(c, px, py, pw, ph, 12, 2, ACCENT);
    if (s->qr_size > 0) {
        /* Black on white, the quiet zone of four modules around it, each
         * module whole pixels so that they come out even. */
        int n = s->qr_size, dots = (int)(300.0f * c->scale) / (n + 8);
        float cell = (float)(dots > 2 ? dots : 2) / c->scale, side = cell * (float)(n + 8);
        float qx = (float)(int)((px + pw - 28 - side) * c->scale) / c->scale;
        float qy = (float)(int)((py + (ph - side) / 2) * c->scale) / c->scale;
        ui_rect(c, qx, qy, side, side, UI_RGB(255, 255, 255));
        for (int my = 0; my < n; my++)
            for (int mx = 0, run; mx < n; mx += run + 1) {
                for (run = 0; mx + run < n && s->qr[my * n + mx + run];)
                    run++;
                if (run)
                    ui_rect(c, qx + (float)(mx + 4) * cell, qy + (float)(my + 4) * cell, (float)run * cell, cell,
                            UI_RGB(0, 0, 0));
            }
        w = qx - 28 - x;
    }
    ui_text(c, UI_BOLD, 24, x, y, TITLE, "Invite friends");
    ui_text_tracked(c, UI_BOLD, 12, 3, x, y + 36, EYEBROW, "ROOM CODE");
    ui_text_tracked(c, UI_BOLD, 40, 6, x, y + 78, ACCENT, s->where ? s->where : "");
    y += 112;
    if (!s->qr_size)
        say = "Friends choose Join online and enter this code.";
    else if (s->invite_how == UI_NET_INVITE_SHOW)
        say = "Scan this with your phone, then send the page's link to your friends. A friend beside you can scan it too.";
    else if (s->invite_how == UI_NET_INVITE_SHARE)
        say = "Share the link with your friends, or let them scan this.";
    else
        say = "Copy the link and send it to your friends, or scan this with your phone to send it from there.";
    y += ui_text_wrap(c, UI_REGULAR, 15, x, y, w, 22, TEXT2, say) + 6;
    if (s->qr_size) {
        const char *link = s->invite_link;
        char fit[96];
        if (!strncmp(link, "https://", 8))
            link += 8;
        ui_text(c, UI_REGULAR, 13, x, y, MUTED, ui_fit_mid(c, UI_REGULAR, 13, w, link, fit, sizeof fit));
        y += 24;
    }
    if (s->invite_how == UI_NET_INVITE_SHARE)
        /* The game stops while another app shows, and the server lets a
         * silent room go after two minutes (docs/online.md). */
        ui_text_wrap(c, UI_REGULAR, 13, x, y, w, 18, TEXT2,
                     "Come back soon: the room closes after two minutes away.");
    snprintf(line, sizeof line, "%d of %d players in", s->players, s->room_max);
    ui_text(c, UI_BOLD, 14, x, by - 34, s->players > 1 ? GOOD : TEXT, line);
    if (s->invite_how == UI_NET_INVITE_SHARE) {
        x = pad_button(c, x, by, ok, s->qr_size ? "Share link" : "Share code");
        x = pad_button(c, x, by, yb, s->qr_size ? "Copy link" : "Copy code");
    } else if (s->invite_how == UI_NET_INVITE_COPY) {
        x = pad_button(c, x, by, ok, s->qr_size ? "Copy link" : "Copy code");
    }
    pad_button(c, x, by, back, "Done");
}

static const char *const find_diff[3] = {"Easy", "Medium", "Hard"};
static const char *const find_shots[3] = {"Shots pass through", "Shots stun", "Shots hurt"};

/* Find a game: the public games of this version, open ones first. */
static void find_page(UiCanvas *c, const UiNet *s)
{
    float y = HERO + 40, rh = 34, top;
    int i, first = 0, show = 5;
    char line[200], fit[200];

    title(c, "FIND A GAME", s->t);
    if (s->find_state == 2) {
        ui_text(c, UI_BOLD, 24, X0, y, TITLE, "No list right now");
        ui_text(c, UI_REGULAR, 15, X0, y + 30, TEXT2,
                ui_fit_end(c, UI_REGULAR, 15, UI_NET_W - 2 * X0, s->find_note ? s->find_note : "", fit, sizeof fit));
        return;
    }
    if (s->find_state == 0) {
        int dots = (int)(s->t * 2.0) % 4;
        char ell[4] = {0};
        for (i = 0; i < dots; i++)
            ell[i] = '.';
        ui_text(c, UI_BOLD, 24, ui_text(c, UI_BOLD, 24, X0, y, TITLE, "Asking the online server"), y, TITLE, ell);
        return;
    }
    if (s->find_n == 0) {
        ui_text(c, UI_BOLD, 24, X0, y, TITLE, "No public games right now");
        ui_text(c, UI_REGULAR, 15, X0, y + 30, TEXT2,
                s->switch_buttons
                    ? "Host online and choose Anyone under Who can join in the room settings (Y), or try again soon."
                    : "Host online and choose Anyone under Who can join in the room settings (X), or try again soon.");
        return;
    }
    snprintf(line, sizeof line, s->find_total == 1 ? "1 public game" : "%d public games", s->find_total);
    ui_text(c, UI_BOLD, 24, X0, y, TITLE, line);
    ui_text(c, UI_REGULAR, 13, X0 + 300, y, MUTED, "Open games first, the closest first. The list updates by itself.");
    top = y + 16;
    if (s->find_sel >= show)
        first = s->find_sel - show + 1;
    for (i = first; i < s->find_n && i < first + show; i++) {
        const UiNetGame *gm = &s->find[i];
        float ry = top + rh * (float)(i - first);
        int on = i == s->find_sel, open = !gm->in_game && !gm->locked && gm->players < gm->max_players;
        const char *st = gm->in_game ? "In a game" : gm->locked ? "Closed" : !open ? "Full" : "Open";
        ui_round_rect(c, X0, ry, UI_NET_W - 2 * X0, rh - 4, 8, on ? SEL : CARD);
        ui_round_frame(c, X0, ry, UI_NET_W - 2 * X0, rh - 4, 8, on ? 2.5f : 1, on ? ACCENT : LINE);
        ui_text(c, UI_BOLD, 15, X0 + 18, ry + 21, open ? (on ? TITLE : TEXT) : DIM, gm->name);
        snprintf(line, sizeof line, "%d of %d players  \xC2\xB7  %s  \xC2\xB7  %s", gm->players, gm->max_players,
                 find_diff[gm->difficulty % 3], find_shots[gm->mp_mode % 3]);
        ui_text(c, UI_REGULAR, 13, X0 + 270, ry + 21, open ? TEXT2 : DIM, line);
        ui_text(c, UI_BOLD, 13, UI_NET_W - X0 - 18 - ui_text_width(c, UI_BOLD, 13, st), ry + 21, open ? GOOD : DIM,
                st);
        /* The estimate (net.c's browse_got): bars as in the lobby, and the
         * number; nothing from a server that doesn't say. */
        if (gm->ping_ms > 0) {
            int n = gm->ping_ms < 40 ? 4 : gm->ping_ms < 80 ? 3 : gm->ping_ms < 150 ? 2 : 1;
            float px = UI_NET_W - X0 - 210;
            snprintf(line, sizeof line, gm->ping_ms >= 1000 ? "over 1 s" : "about %d ms",
                     (gm->ping_ms + 5) / 10 * 10);
            signal_bars(c, px, ry + 6, open ? n : 0);
            ui_text(c, UI_REGULAR, 13, px + 32, ry + 21, open ? TEXT2 : DIM, line);
        }
    }
    if (s->find_n > show) {
        int last = first + show < s->find_n ? first + show : s->find_n;
        snprintf(line, sizeof line, "Games %d to %d of %d: up and down for the rest", first + 1, last,
                 s->find_total);
        ui_text(c, UI_REGULAR, 12, X0, top + rh * show + 10, DIM, line);
    }
    if (s->find_note && *s->find_note)
        ui_text(c, UI_REGULAR, 13, X0 + 360, top + rh * show + 10, ACCENT, s->find_note);
}

/* The menu's banner, top right over the scene: a newer release, and the
 * button (the Xbox Y's place: the Switch's X) that offers it. */
static void update_banner(UiCanvas *c, const UiNet *s)
{
    char line[96];
    float w = 300, h = 48, x = UI_NET_W - X0 - w, y = 22;

    snprintf(line, sizeof line, "Update available: v%s", s->update_version);
    ui_round_rect(c, x, y, w, h, 10, UI_RGBA(18, 19, 28, 220));
    ui_round_frame(c, x, y, w, h, 10, 1.5f, ACCENT);
    ui_text(c, UI_BOLD, 14, x + 16, y + 29, TITLE, line);
    pad_button(c, x + w - 98, y + 29, s->switch_buttons ? "X" : "Y", "Update");
}

static const UiNotesStyle notes_style = {15, 22, TEXT2, TITLE, ACCENT, LINE, CARD};

/* The notes' panel on the update page. */
#define NOTES_X (X0 + 18)
#define NOTES_Y (HERO_NOTES + 162)
#define NOTES_W (UI_NET_W - 2 * X0 - 30)
#define NOTES_H (UI_NET_H - 50 - NOTES_Y - 12)

float ui_net_update_scroll_max(UiCanvas *c, const UiNet *s)
{
    float h;

    if (!s->update_notes || !*s->update_notes)
        return 0;
    h = ui_notes_height(c, &notes_style, s->update_notes, NOTES_W);
    if (h > NOTES_H)
        h = ui_notes_height(c, &notes_style, s->update_notes, NOTES_W - 18);
    return h > NOTES_H ? h - NOTES_H : 0;
}

/* The ask, with the release's notes: what happens in a line or two, then
 * the notes in a panel the stick or the pad scrolls. */
static void update_ask_notes(UiCanvas *c, const UiNet *s, const char *ok, const char *back)
{
    char head[96], eyebrow[96];
    float ty = HERO_NOTES + 38, x = X0, y = UI_NET_H - 26, py = NOTES_Y - 12;
    const char *v = s->update_version ? s->update_version : "?";
    const char *how;

    title_h(c, "UPDATE", s->t, HERO_NOTES);
    snprintf(head, sizeof head, "Update to v%s?", v);
    ui_text(c, UI_BOLD, 24, X0, ty, TITLE, head);
#if defined(__linux__) && !defined(__SWITCH__)
    how = "The new version downloads into this game's folder and is checked against the release's SHA256SUMS; "
          "then the game closes. Start it again from Steam or the launcher.";
#else
    how = s->update_restarts
              ? "The new gdl.nro downloads next to this one and is checked against the release's SHA256SUMS; then "
                "it replaces this one and the game starts again."
              : "The new gdl.nro downloads next to this one and is checked against the release's SHA256SUMS; then "
                "it replaces this one and the game closes. The next page says how to start it.";
#endif
    ui_text_wrap(c, UI_REGULAR, 15, X0, ty + 28, UI_NET_W - 2 * X0, 22, TEXT2, how);
    ui_text(c, UI_REGULAR, 15, X0, ty + 72, GOOD, "Your saves and settings stay as they are.");
    snprintf(eyebrow, sizeof eyebrow, "WHAT'S NEW IN V%s", v);
    ui_text_tracked(c, UI_BOLD, 12, 2, X0, py - 10, ACCENT, eyebrow);
    ui_round_rect(c, X0, py, UI_NET_W - 2 * X0, NOTES_H + 24, 10, CARD);
    ui_round_frame(c, X0, py, UI_NET_W - 2 * X0, NOTES_H + 24, 10, 1, LINE);
    ui_notes_draw(c, &notes_style, s->update_notes, NOTES_X, NOTES_Y, NOTES_W, NOTES_H, s->update_scroll);
    x = pad_button(c, x, y, ok, "Update");
    pad_button(c, x, y, back, "Back");
    if (ui_net_update_scroll_max(c, s) > 0) {
        const char *hint = "Up and down scroll the notes";
        ui_text(c, UI_REGULAR, 13, UI_NET_W - X0 - ui_text_width(c, UI_REGULAR, 13, hint), y, MUTED, hint);
    }
}

static void update_page(UiCanvas *c, const UiNet *s, const char *ok, const char *back)
{
    char head[96], fit[200];
    float ty = HERO + 40, x = X0, y = UI_NET_H - 26;
    const char *v = s->update_version ? s->update_version : "?";

    if (s->update_step == UI_NET_UPD_ASK && s->update_notes && *s->update_notes) {
        update_ask_notes(c, s, ok, back);
        return;
    }
    title(c, "UPDATE", s->t);
    switch (s->update_step) {
    case UI_NET_UPD_ASK:
        snprintf(head, sizeof head, "Update to v%s?", v);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, head);
#if defined(__linux__) && !defined(__SWITCH__)
        /* The Linux folder build (src/update/update_linux.c). */
        ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2,
                "The new version downloads into this game's folder and is checked against the");
        ui_text(c, UI_REGULAR, 15, X0, ty + 54, TEXT2,
                "release's SHA256SUMS; then it replaces this one and the game closes. Start it");
        ui_text(c, UI_REGULAR, 15, X0, ty + 78, TEXT2, "again from Steam or the launcher.");
        ty += 24;
        ui_text(c, UI_REGULAR, 15, X0, ty + 90, GOOD, "Your disc, saves and settings stay as they are.");
#else
        ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2,
                "The new gdl.nro downloads to the SD card next to this one and is checked against the");
        if (s->update_restarts) {
            ui_text(c, UI_REGULAR, 15, X0, ty + 54, TEXT2,
                    "release's SHA256SUMS; then it replaces this one and the game starts again.");
        } else {
            ui_text(c, UI_REGULAR, 15, X0, ty + 54, TEXT2,
                    "release's SHA256SUMS; then it replaces this one and the game closes. Start the");
            ui_text(c, UI_REGULAR, 15, X0, ty + 78, TEXT2,
                    "new version from the Homebrew Menu; the next page says how.");
            ty += 24;
        }
        ui_text(c, UI_REGULAR, 15, X0, ty + 90, GOOD, "Your saves and settings stay as they are.");
#endif
        x = pad_button(c, x, y, ok, "Update");
        pad_button(c, x, y, back, "Back");
        break;
    case UI_NET_UPD_DOWNLOADING: {
        double f = s->update_frac < 0 ? 0 : s->update_frac > 1 ? 1 : s->update_frac;
        snprintf(head, sizeof head, "Downloading v%s", v);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, head);
        ui_round_rect(c, X0, ty + 26, UI_NET_W - 2 * X0, 10, 5, LINE);
        if (f > 0)
            ui_round_rect(c, X0, ty + 26, (UI_NET_W - 2 * X0) * (float)f, 10, 5, ACCENT);
        snprintf(head, sizeof head, "%d%%", (int)(f * 100 + 0.5));
        ui_text(c, UI_REGULAR, 15, X0, ty + 62, TEXT2, head);
        break;
    }
    case UI_NET_UPD_NOTIFY:
        snprintf(head, sizeof head, "v%s is out", v);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, head);
        ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2, "Get it from the project's releases:");
        if (s->update_note && *s->update_note)
            ui_text(c, UI_REGULAR, 15, X0, ty + 54, ACCENT,
                    ui_fit_mid(c, UI_REGULAR, 15, UI_NET_W - 2 * X0, s->update_note, fit, sizeof fit));
        pad_button(c, x, y, back, "Back");
        break;
    case UI_NET_UPD_FAILED:
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, "The update didn't finish");
        ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2, "Nothing was changed: this version stays.");
        if (s->update_note && *s->update_note)
            ui_text(c, UI_REGULAR, 13, X0, ty + 60, MUTED, /* the reason is at its end, after an address */
                    ui_fit_mid(c, UI_REGULAR, 13, UI_NET_W - 2 * X0, s->update_note, fit, sizeof fit));
        pad_button(c, x, y, back, "Back");
        break;
    default:
        snprintf(head, sizeof head, "Updated to v%s", v);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, head);
        ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2,
                s->update_note && *s->update_note ? s->update_note : "Starting the new version.");
        pad_button(c, x, y, ok, "Quit");
        break;
    }
}

/* Join online: the room code, six boxes. */
static void code_page(UiCanvas *c, const UiNet *s)
{
    float y = HERO + 40, bx = X0, bw = 64, bh = 76;
    int i;

    title(c, "JOIN ONLINE", s->t);
    ui_text(c, UI_BOLD, 24, X0, y, TITLE, "Enter the room code");
    ui_text(c, UI_REGULAR, 15, X0, y + 28, TEXT2, "Six letters and numbers, from the host's screen.");
    y += 48;
    for (i = 0; i < 6; i++) {
        int on = i == s->code_pos;
        char ch[2] = {s->code[i], 0};
        ui_round_rect(c, bx, y, bw, bh, 10, on ? SEL : CARD);
        ui_round_frame(c, bx, y, bw, bh, 10, on ? 2.5f : 1, on ? ACCENT : LINE);
        if (ch[0])
            ui_center_text(c, UI_BOLD, 40, bx, y, bw, bh, TITLE, ch);
        else if (on && (int)(s->t * 2.0) % 2)
            ui_rect(c, bx + 18, y + bh - 18, bw - 36, 3, ACCENT);
        bx += bw + 12;
    }
    y += bh + 30;
    ui_text(c, UI_REGULAR, 13, X0, y, MUTED,
            "Type it, or pick each letter with up and down and move with left and right.");
    if (s->note && *s->note) {
        char fit[200];
        ui_text(c, UI_REGULAR, 13, X0, y + 24, ACCENT,
                ui_fit_end(c, UI_REGULAR, 13, UI_NET_W - 2 * X0, s->note, fit, sizeof fit));
    }
}

void ui_net_draw(UiCanvas *c, const UiNet *s)
{
    /* The button in the Xbox A's place selects, as in the game: the
     * Switch's B (bottom), labelled as the Switch has it. */
    const char *ok = s->switch_buttons ? "B" : "A", *back = s->switch_buttons ? "A" : "B";
    float x = X0, y = UI_NET_H - 26;

    ui_clear(c, BG);
    if (s->page == UI_NET_UPDATE) {
        update_page(c, s, ok, back);
        return;
    }
    if (s->page == UI_NET_DESYNC) {
        char line[200], fit[200];
        float ty = HERO + 40;
        title(c, s->online ? "ONLINE GAME" : "LAN GAME", s->t);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, "The two games came apart");
        snprintf(line, sizeof line,
                 "From frame %u the consoles no longer played the same game, so this session can't go on.",
                 s->desync_frame);
        ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2,
                ui_fit_end(c, UI_REGULAR, 15, UI_NET_W - 2 * X0, line, fit, sizeof fit));
        ui_text(c, UI_REGULAR, 15, X0, ty + 54, TEXT2,
                s->online ? "Start the game again on every console and host a new online game."
                          : "Start the game again on every console and host a new LAN game.");
        if (s->note && *s->note) {
            ui_text(c, UI_REGULAR, 13, X0, ty + 90, MUTED, "A report for fixing it was saved to:");
            ui_text(c, UI_REGULAR, 13, X0, ty + 110, MUTED,
                    ui_fit_mid(c, UI_REGULAR, 13, UI_NET_W - 2 * X0, s->note, fit, sizeof fit));
        }
        pad_button(c, x, y, ok, "Quit");
        return;
    }
    if (s->page == UI_NET_ENDED) {
        float ty = HERO + 40;
        title(c, s->online ? "ONLINE GAME" : "LAN GAME", s->t);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, s->end_title ? s->end_title : "The game is over");
        if (s->end_line && *s->end_line)
            ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2, s->end_line);
        ui_text(c, UI_REGULAR, 15, X0, ty + 54, TEXT2,
                s->end_back ? "Press the button to go back to the start screen." : "The game closes now.");
        pad_button(c, x, y, ok, s->end_back ? "Back" : "Quit");
        return;
    }
    if (s->page == UI_NET_REFUSED) {
        float ty = HERO + 40;
        title(c, s->online ? "ONLINE GAME" : "LAN GAME", s->t);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, s->end_title ? s->end_title : "The host didn't let this console in");
        if (s->end_line && *s->end_line)
            ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2, s->end_line);
        ui_text(c, UI_REGULAR, 15, X0, ty + 54, TEXT2,
                s->end_back ? "Press the button to go back to the start screen." : "The game closes now.");
        pad_button(c, x, y, ok, s->end_back ? "Back" : "Quit");
        return;
    }
    if (s->page == UI_NET_CODE) {
        code_page(c, s);
        x = pad_button(c, x, y, ok, "Join");
        if (s->paste_hint)
            x = pad_button(c, x, y, s->switch_buttons ? "X" : "Y", "Paste");
        pad_button(c, x, y, back, "Back");
        return;
    }
    if (s->page == UI_NET_FIND) {
        const char *xb = s->switch_buttons ? "Y" : "X", *yb = s->switch_buttons ? "X" : "Y";
        find_page(c, s);
        if (s->find_state == 1 && s->find_n > 0) {
            x = pad_button(c, x, y, ok, "Join");
            x = pad_button(c, x, y, yb, "Quick join");
        }
        x = pad_button(c, x, y, xb, "Refresh");
        pad_button(c, x, y, back, "Back");
        return;
    }
    if (s->page == UI_NET_CONTROLS) {
        controls_page(c, s, ok, back);
        return;
    }
    if (s->page == UI_NET_LOBBY)
        lobby(c, s);
    else
        menu(c, s);
    if (s->page == UI_NET_MENU && s->update_version)
        update_banner(c, s);
    if (s->page == UI_NET_MENU && s->no_pad)
        no_pad_box(c);
    if (s->page == UI_NET_MENU && s->sync_note && *s->sync_note) {
        /* Cross-save's sync at start, bottom right over the scene. */
        char fit[300];
        const char *t = ui_fit_end(c, UI_REGULAR, 13, 420, s->sync_note, fit, sizeof fit);
        float tw = ui_text_width(c, UI_REGULAR, 13, t);
        ui_text(c, UI_REGULAR, 13, UI_NET_W - X0 - tw, UI_NET_H - 26, MUTED, t);
    }
    if (s->page == UI_NET_MENU) {
        x = pad_button(c, x, y, ok, "Select");
        ui_round_rect(c, x + 7, y - 16, 8, 22, 2, UI_RGB(52, 54, 62));
        ui_round_rect(c, x, y - 9, 22, 8, 2, UI_RGB(52, 54, 62));
        x = ui_text(c, UI_REGULAR, 13, x + 30, y, TEXT2, "Move") + 26;
        /* The Xbox X's place: the Switch's Y. */
        if (s->report_hint)
            pad_button(c, x, y, s->switch_buttons ? "Y" : "X", "Report a problem");
    } else if (s->settings_open) {
        settings_panel(c, s, ok, back, s->switch_buttons ? "Y" : "X");
    } else if (s->invite_open) {
        invite_panel(c, s, ok, back, s->switch_buttons ? "X" : "Y");
    } else if (s->kick_confirm) {
        /* Remove a player: asked first, over the lobby. */
        char head[64];
        float pw = 560, ph = 150, px = (UI_NET_W - pw) / 2, py = 190;
        ui_rect(c, 0, 0, UI_NET_W, UI_NET_H, UI_RGBA(6, 7, 12, 170));
        ui_round_rect(c, px, py, pw, ph, 12, CARD);
        ui_round_frame(c, px, py, pw, ph, 12, 2, ACCENT);
        snprintf(head, sizeof head, "Remove player %d?", s->kick_confirm);
        ui_text(c, UI_BOLD, 22, px + 24, py + 42, TITLE, head);
        ui_text(c, UI_REGULAR, 14, px + 24, py + 72, TEXT2, "They go back to their start screen and can't join");
        ui_text(c, UI_REGULAR, 14, px + 24, py + 94, TEXT2, "this room again.");
        x = pad_button(c, px + 24, py + 130, ok, "Remove");
        pad_button(c, x, py + 130, back, "Cancel");
    } else {
        /* The lobby's buttons: what each does here. */
        const char *xb = s->switch_buttons ? "Y" : "X", *yb = s->switch_buttons ? "X" : "Y";
        if (s->mode == 1 && s->players > 1 && s->stage != STARTING) {
            uint32_t col = s->all_ready ? TEXT : DIM, col2 = s->all_ready ? TEXT2 : DIM;
            if (s->switch_buttons)
                x = ui_text(c, UI_REGULAR, 13, ui_text(c, UI_BOLD, 13, x, y, col, "+") + 8, y, col2, "Start") + 26;
            else
                x = ui_text(c, UI_REGULAR, 13, ui_text(c, UI_BOLD, 13, x, y, col, "START") + 8, y, col2,
                            "or Enter: Start") + 26;
            if (s->sel_player > 0)
                x = pad_button(c, x, y, yb, "Remove player");
        }
        if (s->mode == 2 && s->stage == WAITING)
            x = pad_button(c, x, y, ok, s->ready ? "Not ready" : "Ready");
        if (s->stage == WAITING && s->mode == 1)
            x = pad_button(c, x, y, xb, "Room settings");
        else if (s->stage == WAITING)
            x = pad_button(c, x, y, xb, s->details ? "Hide details" : "Details");
        x = pad_button(c, x, y, back, "Leave");
        if (s->invite_hint && s->online && s->mode == 1 && s->stage == WAITING)
            pill_button(c, x, y, s->switch_buttons ? "R" : "RB", "Invite friends");
    }
    if (s->page == UI_NET_LOBBY && s->toast && *s->toast) {
        float tw = ui_text_width(c, UI_BOLD, 14, s->toast) + 40, tx = UI_NET_W - X0 - tw, ty = UI_NET_H - 64;
        ui_round_rect(c, tx, ty, tw, 34, 10, UI_RGBA(18, 19, 28, 235));
        ui_round_frame(c, tx, ty, tw, 34, 10, 1.5f, GOOD);
        ui_text(c, UI_BOLD, 14, tx + 20, ty + 22, TITLE, s->toast);
    }
}

void ui_net_notice(UiCanvas *c, const char *text, const char *line, double t)
{
    float w = UI_NET_NOTICE_W, h = UI_NET_NOTICE_H, x = 28;
    int dots = (int)(t * 2.0) % 4, i;
    char ell[4] = {0};

    for (i = 0; i < dots; i++)
        ell[i] = '.';
    /* A plain band: the window shows it as it is, without blending. */
    ui_clear(c, BG);
    ui_round_frame(c, 4, 4, w - 8, h - 8, 10, 2, ACCENT);
    x = ui_text(c, UI_BOLD, 26, x, line && *line ? 44 : 58, TITLE, text);
    ui_text(c, UI_BOLD, 26, x, line && *line ? 44 : 58, TITLE, ell);
    if (line && *line) {
        char fit[200];
        ui_text(c, UI_REGULAR, 15, 28, 74, TEXT2, ui_fit_end(c, UI_REGULAR, 15, w - 56, line, fit, sizeof fit));
    }
}
