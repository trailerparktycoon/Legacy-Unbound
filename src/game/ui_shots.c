/* gdl_ui_shots: the start screen's menu, Controls and netplay pages
 * (launcher/ui_net.c) drawn headless to PPM files, at the PC's 1920 x 1080
 * (A and B on the buttons) and the Switch's 1280 x 720 (its own button
 * names), for checking a page without a window or a console. No game, no GL,
 * no network: each page is a UiNet filled in as net_screen.c fills it.
 *
 *     gdl_ui_shots <out folder>
 *
 * writes <page>-pc.ppm and <page>-switch.ppm for every page below, and
 * <page>-android.ppm where Android's differs. The Controls page has the names
 * of the buttons and keys gdl.ini's defaults bind, or GDL_KEY_<CONTROL> and
 * GDL_BUTTON_<CONTROL> do. */
#include "gdl_pad_layout.h"
#include "ui_font.h"
#include "ui_net.h"
#include "net_wire.h"
#include "gdl_invite.h"
#include "gdl_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* GDL_SHOT_WIDTH=<pixels> draws every page that wide instead, 16:9: 2560
 * for a 1440p screen, 3840 for 4K. */
static int save(const char *dir, const char *name, const char *suffix, const UiNet *s, int w, int h)
{
    const char *wide = getenv("GDL_SHOT_WIDTH");
    char path[1024];
    uint32_t *px;
    UiCanvas c;
    FILE *f;

    if (wide && atoi(wide) > 0) {
        w = atoi(wide);
        h = w * 9 / 16;
    }
    px = (uint32_t *)malloc((size_t)w * h * 4);
    if (!px)
        return -1;
    ui_font_flush();
    ui_canvas_init(&c, px, w, h, (float)w / UI_NET_W);
    ui_net_draw(&c, s);
    snprintf(path, sizeof path, "%s/%s-%s.ppm", dir, name, suffix);
    f = fopen(path, "wb");
    if (!f) {
        free(px);
        return -1;
    }
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        unsigned char b[3] = {(unsigned char)(px[i] >> 16), (unsigned char)(px[i] >> 8), (unsigned char)px[i]};
        fwrite(b, 1, 3, f);
    }
    fclose(f);
    free(px);
    printf("%s\n", path);
    return 0;
}

static int android;

static int both(const char *dir, const char *name, UiNet s)
{
    s.t = 31.0;
    for (int i = 0; i < 4; i++) /* as net_screen.c */
        s.bars[i] = netw_bars(s.ping[i], s.loss[i]);
    s.all_ready = ((s.ready_mask | 1u) & s.in_mask) == s.in_mask;
    if (s.mode == 2 && s.you)
        s.ready = (s.ready_mask >> (s.you - 1)) & 1;
    s.switch_buttons = 0;
    if (save(dir, name, "pc", &s, 1920, 1080) != 0)
        return -1;
    s.copy_hint = 0; /* the keyboard's hint */
    s.invite_how = UI_NET_INVITE_SHARE;
    if (android && save(dir, name, "android", &s, 1920, 1080) != 0)
        return -1;
    s.switch_buttons = 1;
    s.invite_how = UI_NET_INVITE_SHOW; /* no clipboard on the Switch */
    s.paste_hint = 0;
    return save(dir, name, "switch", &s, 1280, 720);
}

/* The Controls page: with the Xbox's names on the PC's picture and the
 * Switch's on the other, or with the keyboard's keys (keys, on both). */
static int controls(const char *dir, const char *name, int play, int keys)
{
    static GdlControlsHelp lines[GDL_CONTROLS_HELP_ROWS];
    char ok[GDL_CONTROLS_HELP_NAME_MAX], back[GDL_CONTROLS_HELP_NAME_MAX];
    UiNet s;
    int i, bad = 0;

    memset(&s, 0, sizeof s);
    s.page = UI_NET_CONTROLS;
    s.t = 31.0;
    s.controls = lines;
    s.controls_play = play;
    gdl_controls_help_key(GDL_CONTROLS_HELP_START, ok, sizeof ok);
    gdl_controls_help_key(GDL_CONTROLS_HELP_BACK, back, sizeof back);
    s.key_ok = keys ? ok : NULL;
    s.key_back = keys ? back : NULL;
    for (i = 0; i < 2; i++) {
        s.switch_buttons = i;
        gdl_glyphs_choose(i ? "switch" : "xbox");
        s.controls_n = gdl_controls_help(keys, lines, GDL_CONTROLS_HELP_ROWS);
        bad |= save(dir, name, i ? "switch" : "pc", &s, i ? 1280 : 1920, i ? 720 : 1080);
    }
    return bad;
}

/* A lobby with the host and joiners in: ping ms and loss %, -1 unknown. */
static UiNet lobby(int mode, int online, int players, int you)
{
    UiNet s;
    memset(&s, 0, sizeof s);
    s.page = UI_NET_LOBBY;
    s.mode = mode;
    s.stage = 3; /* GDL_NET_WAITING */
    s.players = players;
    s.you = you;
    s.online = online;
    s.where = online ? "K7QX2M" : "192.0.2.20";
    s.note = mode == 1 && online ? "hosting online: room code K7QX2M (protocol 7); press START to begin once the "
                                   "others are in" : "";
    for (int i = 0; i < 4; i++) {
        s.ping[i] = -1;
        s.loss[i] = -1;
        s.path[i] = 1;
    }
    s.in_mask = (unsigned)((1u << players) - 1);
    s.delay = 3;
    s.delay_auto = 1;
    s.sel_player = -1;
    /* The room's settings (as net_screen.c's room_show). */
    s.room_known = 1;
    s.room_max = 4;
    s.room_difficulty = 1;
    netw_room_name(7, 8, 9, s.room_name, sizeof s.room_name);
    return s;
}

static void game(UiNetGame *g, const char *code, unsigned a, unsigned b, int players, int most, int in_game,
                 int locked, int diff, int mp)
{
    memcpy(g->code, code, 7);
    netw_room_name(a, b, a + b, g->name, sizeof g->name);
    g->players = players;
    g->max_players = most;
    g->in_game = in_game;
    g->locked = locked;
    g->difficulty = diff;
    g->mp_mode = mp;
    g->ping_ms = 0;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    UiNet s;
    int bad = 0;

    if (ui_font_init() != 0) {
        fprintf(stderr, "gdl_ui_shots: no fonts\n");
        return 1;
    }

    /* The menu, with everything it can show at once; without a controller
     * (Android); and the Controls page. */
    memset(&s, 0, sizeof s);
    s.page = UI_NET_MENU;
    s.server = "legacy-unbound.example";
    s.report_hint = 1;
    bad |= both(dir, "menu", s);
    s.sel = UI_NET_SHOW_CONTROLS;
    s.update_version = "1.2.0";
    s.sync_note = "Saves synced: your other device's newer saves are here now.";
    bad |= both(dir, "menu-controls", s);
    s.no_pad = 1;
    s.sel = UI_NET_PLAY;
    bad |= both(dir, "menu-no-pad", s);
    bad |= controls(dir, "controls", 0, 0);
    bad |= controls(dir, "controls-first", 1, 0);
    bad |= controls(dir, "controls-keys", 0, 1);
    bad |= controls(dir, "controls-first-keys", 1, 1);

    /* The pages a session's end shows (back to the start screen). */
    memset(&s, 0, sizeof s);
    s.page = UI_NET_ENDED;
    s.end_back = 1;
    s.end_title = "The host ended the game";
    s.end_line = "The session is over on every console.";
    bad |= both(dir, "ended-host", s);
    s.online = 1;
    s.end_line = "The host is back in its lobby: choose Join online (room K7QX2M is filled in) to play again.";
    bad |= both(dir, "ended-host-lobby", s);
    s.end_title = "You were removed by the host";
    s.end_line = "The host took this console out of the game.";
    bad |= both(dir, "ended-kicked", s);
    s.online = 0;
    s.end_title = "Connection lost";
    s.end_line = "Nothing came from the host for 20 seconds.";
    bad |= both(dir, "ended-lost", s);

    /* Joining while the host plays. */
    memset(&s, 0, sizeof s);
    s.page = UI_NET_REFUSED;
    s.online = 1;
    s.end_back = 1;
    s.end_title = "The game has already started";
    s.end_line = "Join again once the host is back in its lobby; the room code stays the same.";
    bad |= both(dir, "refused-playing", s);
    s.end_title = "You were removed by the host";
    s.end_line = "The host took this console out of this game; it can't join it again.";
    bad |= both(dir, "refused-kicked", s);
    s.end_title = "Your game is out of date";
    s.end_line = "Update to play online.";
    bad |= both(dir, "refused-old-game", s);
    s.end_title = "The online server is out of date";
    s.end_line = "It needs an update before this version of the game can play online. Try again later.";
    bad |= both(dir, "refused-old-server", s);

    /* Join online, the last room's code filled in. */
    memset(&s, 0, sizeof s);
    s.page = UI_NET_CODE;
    memcpy(s.code, "K7QX2M", 7);
    s.code_pos = 5;
    s.paste_hint = 1;
    s.note = "The last room's code is filled in.";
    bad |= both(dir, "code-prefilled", s);
    /* An invite link opened on Android. */
    s.note = "This is the room from your invite. Choose Join to go in.";
    bad |= both(dir, "code-invite", s);

    /* The host's lobby: one joiner ready, one not; Start waits. */
    s = lobby(1, 1, 3, 1);
    s.ready_mask = 1u << 1;
    s.ping[1] = 23;
    s.loss[1] = 0;
    s.ping[2] = 96;
    s.loss[2] = 4;
    s.path[2] = 2;
    s.copy_hint = 1;
    s.copy_link = 1; /* the build's own server: an invite link */
    s.invite_hint = 1;
    s.invite_how = UI_NET_INVITE_COPY;
    bad |= both(dir, "host-lobby-not-ready", s);
    s.ready_mask = (1u << 1) | (1u << 2);
    bad |= both(dir, "host-lobby-all-ready", s);
    s.details = 1;
    bad |= both(dir, "host-lobby-details", s);
    s.details = 0;
    s.toast = "Room code copied";
    bad |= both(dir, "host-lobby-copied", s);
    s.toast = NULL;
    s.sel_player = 2;
    bad |= both(dir, "host-lobby-select", s);
    s.kick_confirm = 3;
    bad |= both(dir, "host-lobby-kick-confirm", s);

    /* The invite panel, alone and with friends in, and on another server
     * (the code alone; the Switch has no such panel). */
    s = lobby(1, 1, 1, 1);
    s.copy_hint = s.copy_link = 1;
    s.invite_hint = 1;
    s.invite_how = UI_NET_INVITE_COPY;
    bad |= both(dir, "host-lobby-alone", s);
    s.invite_open = 1;
    ui_net_invite(&s, GDL_INVITE_WEB "K7QX2M");
    android = 1;
    bad |= both(dir, "host-invite", s);
    s.toast = "Invite link copied";
    s.players = 3;
    s.in_mask = 7;
    bad |= both(dir, "host-invite-copied", s);
    s.toast = NULL;
    ui_net_invite(&s, "");
    bad |= both(dir, "host-invite-code-only", s);
    android = 0;

    /* A LAN host with four players, every signal strength. */
    s = lobby(1, 0, 4, 1);
    s.ready_mask = 0xE;
    s.ping[1] = 12;
    s.loss[1] = 0;
    s.ping[2] = 60;
    s.loss[2] = 0;
    s.ping[3] = 200;
    s.loss[3] = 3;
    bad |= both(dir, "host-lobby-lan-bars", s);
    /* Its Details, with the links between the joiners (the mesh). */
    s.details = 1;
    s.mesh = 1;
    memset(s.mesh_ping, 0xFF, sizeof s.mesh_ping);
    s.mesh_ping[1][2] = s.mesh_ping[2][1] = 14;
    s.mesh_ping[1][3] = s.mesh_ping[3][1] = 180;
    s.mesh_ping[2][3] = 95;
    bad |= both(dir, "host-lobby-lan-mesh", s);
    /* Online: two joiners with a direct path, one pair without. */
    s = lobby(1, 1, 4, 1);
    s.ready_mask = 0xE;
    s.ping[1] = 31;
    s.loss[1] = s.loss[2] = s.loss[3] = 0;
    s.ping[2] = 48;
    s.ping[3] = 120;
    s.path[1] = s.path[2] = 1;
    s.path[3] = 2;
    s.details = 1;
    s.mesh = 1;
    memset(s.mesh_ping, 0xFF, sizeof s.mesh_ping);
    s.mesh_ping[1][2] = s.mesh_ping[2][1] = 40;
    s.mesh_ping[1][3] = s.mesh_ping[3][1] = -2;
    s.mesh_ping[2][3] = s.mesh_ping[3][2] = -2;
    bad |= both(dir, "host-lobby-online-mesh", s);

    /* A joiner's lobby, before and after it is ready. */
    s = lobby(2, 1, 3, 2);
    s.ping[0] = s.ping[1] = 31;
    s.loss[0] = s.loss[1] = 0;
    s.ping[2] = 120;
    s.loss[2] = 0;
    s.path[2] = 2;
    s.ready_mask = 1u << 2;
    bad |= both(dir, "join-lobby-not-ready", s);
    s.ready_mask |= 1u << 1;
    bad |= both(dir, "join-lobby-ready", s);

    /* The host left while this console was joining: it asks again. */
    s = lobby(2, 1, 0, 0);
    s.stage = 2; /* GDL_NET_JOINING */
    s.again = 1;
    bad |= both(dir, "join-again", s);
    s.online = 0;
    bad |= both(dir, "join-again-lan", s);

    /* The host's room settings: the summary line, then the panel on each
     * row; listed online, so the name row shows. */
    s = lobby(1, 1, 2, 1);
    s.ready_mask = 0x3;
    s.ping[1] = 40;
    s.loss[1] = 0;
    s.room_listed = 1;
    s.room_difficulty = 2;
    s.room_mp = 1;
    s.room_max = 3;
    bad |= both(dir, "host-lobby-room-line", s);
    s.settings_open = 1;
    s.settings_row = UI_NET_ROW_WHO;
    bad |= both(dir, "host-room-settings-who", s);
    s.settings_row = UI_NET_ROW_SHOTS;
    bad |= both(dir, "host-room-settings-shots", s);
    s.settings_row = UI_NET_ROW_NAME;
    bad |= both(dir, "host-room-settings-name", s);
    /* A LAN host: no listing or name rows. */
    s = lobby(1, 0, 2, 1);
    s.settings_open = 1;
    s.settings_row = UI_NET_ROW_PLAYERS;
    s.room_locked = 1;
    bad |= both(dir, "host-room-settings-lan", s);

    /* A joiner after the host changed the settings. */
    s = lobby(2, 1, 2, 2);
    s.ping[0] = s.ping[1] = 31;
    s.loss[0] = s.loss[1] = 0;
    s.room_changed = 1;
    s.room_difficulty = 0;
    s.room_mp = 2;
    bad |= both(dir, "join-lobby-room-changed", s);

    /* The menu with Find a game, and its page. */
    memset(&s, 0, sizeof s);
    s.page = UI_NET_MENU;
    s.server = "legacy-unbound.example";
    s.sel = UI_NET_FIND_ONLINE;
    bad |= both(dir, "menu-find", s);
    memset(&s, 0, sizeof s);
    s.page = UI_NET_FIND;
    s.find_state = 1;
    game(&s.find[0], "K7QX2M", 3, 4, 3, 4, 0, 0, 1, 0);
    game(&s.find[1], "PQ2RT7", 10, 20, 1, 2, 0, 0, 2, 2);
    game(&s.find[2], "ABCDEF", 5, 6, 2, 2, 0, 0, 0, 1);
    game(&s.find[3], "GHJKMN", 17, 1, 2, 4, 1, 0, 1, 0);
    game(&s.find[4], "XYZ234", 30, 28, 1, 4, 0, 1, 1, 0);
    game(&s.find[5], "Q9W8E7", 2, 31, 4, 4, 0, 0, 1, 2);
    /* Estimates as net.c's browse_got gives them: closest open first. */
    s.find[0].ping_ms = 34;
    s.find[1].ping_ms = 72;
    s.find[2].ping_ms = 61;
    s.find[3].ping_ms = 180;
    s.find[4].ping_ms = 0; /* the host hasn't said yet */
    s.find[5].ping_ms = 48;
    s.find_n = 6;
    s.find_total = 6;
    s.find_sel = 1;
    bad |= both(dir, "find-list", s);
    s.find_n = s.find_total = 0;
    bad |= both(dir, "find-empty", s);
    s.find_state = 2;
    s.find_note = "The online server doesn't answer, or is too old to list games. Try again later.";
    bad |= both(dir, "find-failed", s);

    /* The update offer: the plain page, then with the release's notes
     * (GDL_SHOT_NOTES, a release body's Markdown, else a short sample),
     * at the top and scrolled to the end. */
    {
        static const char sample[] = "**Legacy Unbound 1.2.0**\n\n"
                                     "- **Online:** rooms keep their code when the host plays again.\n"
                                     "- Your saves carry over as they are.\n";
        static char md[65536], notes[GDL_UPDATE_NOTES_MAX];
        const char *path = getenv("GDL_SHOT_NOTES"), *v = getenv("GDL_SHOT_VERSION");
        FILE *f = path && *path ? fopen(path, "rb") : NULL;
        UiCanvas c;
        uint32_t px[1];

        if (f) {
            md[fread(md, 1, sizeof md - 1, f)] = 0;
            fclose(f);
        }
        gdl_release_notes(f ? md : sample, notes, sizeof notes);
        memset(&s, 0, sizeof s);
        s.page = UI_NET_UPDATE;
        s.update_step = UI_NET_UPD_ASK;
        s.update_version = v && *v ? v : "1.2.0";
        bad |= both(dir, "update-ask", s);
        s.update_notes = notes;
        bad |= both(dir, "update-ask-notes", s);
        ui_canvas_init(&c, px, 1, 1, 1.0f);
        s.update_scroll = ui_net_update_scroll_max(&c, &s);
        if (s.update_scroll > 0)
            bad |= both(dir, "update-ask-notes-end", s);
    }
    return bad ? 1 : 0;
}
