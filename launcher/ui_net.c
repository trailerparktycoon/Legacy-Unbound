/* The start screen and LAN lobby (ui_net.h), in the launcher's theme: its
 * scene and title, three choices, and in the lobby the players gathered so
 * far and what the console is doing. */
#include "ui_net.h"

#include "ui_font.h"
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

static void title(UiCanvas *c, const char *eyebrow, double t)
{
    float size = 46, base = HERO - 30;
    int k;

    ui_scene_draw(c, 0, 0, UI_NET_W, HERO, t);
    ui_vgrad_rect(c, 0, HERO - 130, UI_NET_W, 130, UI_RGBA(0, 0, 0, 0), UI_RGBA(6, 7, 12, 120));
    ui_rect(c, 0, HERO, UI_NET_W, 1, LINE);
    for (k = 1; k <= 3; k++) {
        ui_text_tracked(c, UI_BOLD, 13, 3, X0 + 0.3f * k, base - size - 6 + k, UI_RGBA(0, 0, 0, 50), eyebrow);
        ui_text(c, UI_DISPLAY, size, X0 + 0.3f * k, base + k, UI_RGBA(0, 0, 0, 50), "Legacy Unbound");
    }
    ui_text_tracked(c, UI_BOLD, 13, 3, X0, base - size - 6, EYEBROW, eyebrow);
    ui_text(c, UI_DISPLAY, size, X0, base, TITLE, "Legacy Unbound");
}

static void menu(UiCanvas *c, const UiNet *s)
{
    static const char *const names[UI_NET_ITEMS] = {"Play", "Host a LAN game", "Join a LAN game", "Host online",
                                                    "Join online"};
    char join_help[160];
    const char *help[UI_NET_ITEMS];
    float y = HERO + 18, h = 40;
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
    title(c, "PLAY", s->t);
    for (i = 0; i < UI_NET_ITEMS; i++) {
        int on = s->sel == i, off = i >= UI_NET_HOST_ONLINE && !have_server;
        char fit[200];
        float hx = X0 + 220;
        ui_round_rect(c, X0, y, UI_NET_W - 2 * X0, h, 10, on ? SEL : CARD);
        ui_round_frame(c, X0, y, UI_NET_W - 2 * X0, h, 10, on ? 2.5f : 1, on ? ACCENT : LINE);
        ui_text(c, UI_BOLD, 17, X0 + 20, y + 26, off ? DIM : on ? TITLE : TEXT, names[i]);
        ui_text(c, UI_REGULAR, 13, hx, y + 25, MUTED,
                ui_fit_end(c, UI_REGULAR, 13, UI_NET_W - X0 - hx - 16, help[i], fit, sizeof fit));
        y += h + 5;
    }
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
               s->stage == WAITING ? "Waiting for the host to start." : "";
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
        else
            snprintf(line, sizeof line, "The host is at %s.", s->where && *s->where ? s->where : "?");
        what = s->stage == STARTING ? "Getting the host's saves." :
               s->stage == WAITING ? "Waiting for the host to start." : "";
    }
    if (s->online && s->mode == 1 && s->stage != LOOKING && s->where && *s->where) {
        /* The room code, large, on the right: what the others type. */
        float cw = ui_text_width_tracked(c, UI_BOLD, 40, 6, s->where);
        float lw = ui_text_width_tracked(c, UI_BOLD, 12, 3, "ROOM CODE");
        float rx = UI_NET_W - X0 - (cw > lw ? cw : lw);
        ui_text_tracked(c, UI_BOLD, 12, 3, rx, y - 10, EYEBROW, "ROOM CODE");
        ui_text_tracked(c, UI_BOLD, 40, 6, rx, y + 32, ACCENT, s->where);
    }
    x = ui_text(c, UI_BOLD, 24, X0, y, TITLE, head);
    if (s->stage != WAITING || s->mode == 1)
        ui_text(c, UI_BOLD, 24, x, y, TITLE, ell);
    y += 30;
    ui_text(c, UI_REGULAR, 15, X0, y, TEXT2, line);
    y += 24;
    ui_text(c, UI_REGULAR, 15, X0, y, s->players > 1 && s->mode == 1 ? GOOD : TEXT2, what);

    /* The players: who is in so far. */
    y += 26;
    for (i = 0; i < 4; i++) {
        float bx = X0 + i * 214.0f, bw = 200, bh = 70;
        int in = s->mode == 1 ? i < s->players : (s->you && (i == 0 || i == s->you - 1));
        ui_round_rect(c, bx, y, bw, bh, 10, in ? SEL : CARD);
        ui_round_frame(c, bx, y, bw, bh, 10, 1, in ? player_color[i] : LINE);
        ui_circle(c, bx + 26, y + 35, 9, in ? player_color[i] : LINE);
        snprintf(line, sizeof line, "Player %d", i + 1);
        ui_text(c, UI_BOLD, 16, bx + 46, y + 32, in ? TEXT : DIM, line);
        {
            /* Online, each link's path: the host's cards show its link to
             * each joiner, a joiner's its own to the host. */
            static const char *const paths[3] = {"connecting", "direct", "relayed"};
            int me = s->mode == 1 ? i == 0 : i == s->you - 1;
            const char *who = !in ? "open" : me ? "you" : i == 0 ? "host" : "in";
            int p = s->path[i] >= 0 && s->path[i] <= 2 ? s->path[i] : 0;
            /* A joiner's round trip to the host (on a joiner, the host's
             * card shows the same, its own link's). */
            int ms = in && i > 0 && !me ? s->ping[i] : in && i == 0 && s->mode == 2 ? s->ping[0] : -1;
            char pm[24] = "";
            if (ms >= 0)
                snprintf(pm, sizeof pm, "  \xC2\xB7  %d ms", ms);
            if (in && s->online && !(s->mode == 1 && i == 0)) {
                snprintf(line, sizeof line, "%s  \xC2\xB7  %s%s", who, paths[p], pm);
                who = line;
            } else if (*pm) {
                snprintf(line, sizeof line, "%s%s", who, pm);
                who = line;
            }
            ui_text(c, UI_REGULAR, 12, bx + 46, y + 51, in ? (p == 1 && s->online ? GOOD : MUTED) : DIM, who);
        }
    }
    if (s->delay > 0 && (s->mode == 2 || s->players > 1)) {
        /* The delay the game starts with: picked from the pings (the
         * slowest player's) unless gdl.ini sets one. */
        snprintf(line, sizeof line, "Input delay %d frames (%d ms)%s", s->delay, s->delay * 34,
                 s->delay_auto ? s->stage == STARTING ? ", from the pings" : " for these pings" : ", as set in gdl.ini");
        ui_text(c, UI_REGULAR, 13, X0, y + 90, MUTED, line);
    }
    if (s->note && *s->note) {
        char fit[200];
        ui_text(c, UI_REGULAR, 12, X0, y + 110, DIM,
                ui_fit_end(c, UI_REGULAR, 12, UI_NET_W - 2 * X0, s->note, fit, sizeof fit));
    }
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

static void update_page(UiCanvas *c, const UiNet *s, const char *ok, const char *back)
{
    char head[96], fit[200];
    float ty = HERO + 40, x = X0, y = UI_NET_H - 26;
    const char *v = s->update_version ? s->update_version : "?";

    title(c, "UPDATE", s->t);
    switch (s->update_step) {
    case UI_NET_UPD_ASK:
        snprintf(head, sizeof head, "Update to v%s?", v);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, head);
        ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2,
                "The new gdl.nro downloads to the SD card next to this one and is checked against the");
        ui_text(c, UI_REGULAR, 15, X0, ty + 54, TEXT2, "release's SHA256SUMS; then it replaces this one and the game starts again.");
        ui_text(c, UI_REGULAR, 15, X0, ty + 90, GOOD, "Your saves and settings stay as they are.");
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
            ui_text(c, UI_REGULAR, 13, X0, ty + 60, MUTED,
                    ui_fit_end(c, UI_REGULAR, 13, UI_NET_W - 2 * X0, s->update_note, fit, sizeof fit));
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
        title(c, "LAN GAME", s->t);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, "The two games came apart");
        snprintf(line, sizeof line,
                 "From frame %u the consoles no longer played the same game, so this session can't go on.",
                 s->desync_frame);
        ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2,
                ui_fit_end(c, UI_REGULAR, 15, UI_NET_W - 2 * X0, line, fit, sizeof fit));
        ui_text(c, UI_REGULAR, 15, X0, ty + 54, TEXT2,
                "Start the game again on every console and host a new LAN game.");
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
        title(c, "LAN GAME", s->t);
        ui_text(c, UI_BOLD, 24, X0, ty, TITLE, s->end_title ? s->end_title : "The game is over");
        if (s->end_line && *s->end_line)
            ui_text(c, UI_REGULAR, 15, X0, ty + 30, TEXT2, s->end_line);
        ui_text(c, UI_REGULAR, 15, X0, ty + 54, TEXT2, "The game closes now.");
        pad_button(c, x, y, ok, "Quit");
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
        pad_button(c, x, y, back, "Back");
        return;
    }
    if (s->page == UI_NET_LOBBY)
        lobby(c, s);
    else
        menu(c, s);
    if (s->page == UI_NET_MENU && s->update_version)
        update_banner(c, s);
    if (s->page == UI_NET_MENU) {
        x = pad_button(c, x, y, ok, "Select");
        ui_round_rect(c, x + 7, y - 16, 8, 22, 2, UI_RGB(52, 54, 62));
        ui_round_rect(c, x, y - 9, 22, 8, 2, UI_RGB(52, 54, 62));
        ui_text(c, UI_REGULAR, 13, x + 30, y, TEXT2, "Move");
    } else {
        if (s->mode == 1 && s->players > 1 && s->stage != STARTING) {
            if (s->switch_buttons)
                x = pad_button(c, x, y, "+", "Start");
            else
                x = ui_text(c, UI_REGULAR, 13, ui_text(c, UI_BOLD, 13, x, y, TEXT, "START") + 8, y, TEXT2,
                            "or Enter: Start") + 26;
        }
        pad_button(c, x, y, back, "Leave");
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
