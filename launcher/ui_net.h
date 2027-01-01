/* The game's start screen (src/game/net_screen.c): Play, or a LAN game to
 * host or join, and the lobby while the consoles gather. Drawn in the
 * launcher's look, in software, on a 960 x 540 layout at any scale. */
#ifndef UI_NET_HEADER
#define UI_NET_HEADER

#include "gdl_controls_help.h"
#include "ui_draw.h"

#define UI_NET_W 960.0f
#define UI_NET_H 540.0f

enum { UI_NET_MENU, UI_NET_LOBBY, UI_NET_DESYNC, UI_NET_ENDED, UI_NET_UPDATE, UI_NET_CODE, UI_NET_REFUSED, UI_NET_FIND,
       UI_NET_CONTROLS };
/* The menu's items. New ones go last: scripts count the presses down to an
 * item (tools/scripts/screentour_long_saves_script.txt). */
enum { UI_NET_PLAY, UI_NET_HOST, UI_NET_JOIN, UI_NET_HOST_ONLINE, UI_NET_JOIN_ONLINE, UI_NET_FIND_ONLINE, UI_NET_SAVES,
       UI_NET_DISC, UI_NET_SHOW_CONTROLS, UI_NET_ITEMS };
/* The host's room settings panel's rows (ui_net_room_rows). */
enum { UI_NET_ROW_WHO, UI_NET_ROW_PLAYERS, UI_NET_ROW_NEW, UI_NET_ROW_DIFFICULTY, UI_NET_ROW_SHOTS, UI_NET_ROW_NAME,
       UI_NET_ROW_DETAILS, UI_NET_ROW_BEST, UI_NET_ROWS };
#define UI_NET_FIND_MAX 40
#define UI_NET_NAME_MAX 40

/* A public game in Find a game's list. */
typedef struct UiNetGame {
    char code[8], name[UI_NET_NAME_MAX];
    int players, max_players, in_game, locked, difficulty, mp_mode;
    int ping_ms; /* about the round trip to its host, 0 unknown (GdlNetListed's) */
} UiNetGame;
/* What the invite panel's button does with the link here (UiNet.invite_how):
 * nothing (the Switch: no clipboard, only the QR code), copies it, or opens
 * Android's share menu (its other button copies). */
enum { UI_NET_INVITE_SHOW, UI_NET_INVITE_COPY, UI_NET_INVITE_SHARE };
/* An invite link's QR code: 33 modules a side for the build's own link. */
#define UI_NET_QR_MAX 57
/* UI_NET_UPDATE's steps (docs/updater.md). */
enum { UI_NET_UPD_ASK, UI_NET_UPD_DOWNLOADING, UI_NET_UPD_FAILED, UI_NET_UPD_RESTART, UI_NET_UPD_NOTIFY };

typedef struct UiNet {
    int page;            /* UI_NET_MENU, UI_NET_LOBBY, UI_NET_DESYNC, UI_NET_ENDED or UI_NET_UPDATE */
    unsigned desync_frame; /* UI_NET_DESYNC: the first frame that differed; note: the report */
    int sel;             /* the menu's item */
    double t;            /* seconds, for the scene */
    int switch_buttons;  /* label the buttons as on the Switch (B select, A back) */
    const char *address; /* the join setting: "auto" or an address */
    /* The lobby (include/gdl_net.h's GdlNetLobby). */
    int mode, stage, players, you;
    const char *where, *note;
    /* Online: the lobby is a room on the server; server is [net] server
     * (NULL or "" when none is set). UI_NET_CODE: the code typed so far
     * (letters, 0 where none yet) and the box the cursor is on. */
    int online;
    int path[4]; /* online: each player's link, include/gdl_net.h's GDL_NET_PATH_* */
    int ping[4]; /* each joiner's round trip to the host in ms, -1 not known */
    int delay, delay_auto; /* the delay so far (0 none), and whether from the pings */
    /* The roster (GdlNetLobby): the players in and the ready ones (masks by
     * port; in_mask 0 when not known), each link's loss (% , -1 unknown)
     * and signal bars (0-4, 0 unknown). all_ready: the host may start;
     * ready: this joiner is. */
    unsigned in_mask, ready_mask;
    int loss[4], bars[4];
    int all_ready, ready;
    int details;         /* each card shows its raw round trip and loss */
    /* The mesh (GdlNetLobby's mesh_ping): mesh_ping[i][k], joiner i's round
     * trip to joiner k in ms (-1 not known, -2 no direct path online); in
     * Details, each joiner's card
     * lists its links to the others. mesh 0: none to show. */
    int mesh;
    int mesh_ping[4][4];
    int again;           /* a joiner whose host left while it was joining: it asks again by itself */
    int sel_player;      /* the host: the joiner card picked (1-3), -1 none */
    int kick_confirm;    /* the host: asking whether to remove this player number (2-4), 0 not */
    int copy_hint;       /* the online host with a keyboard: Ctrl+C copies the room code */
    int copy_link;       /* ... as an invite link (the build's own server, include/gdl_invite.h) */
    /* The online host's invite panel (the right shoulder button): whether
     * there is one here (the footer's hint), open, what its button does
     * (UI_NET_INVITE_*), the link ("" on another server: the code alone)
     * and its QR code, qr_size modules a side (0 none). */
    int invite_hint, invite_open, invite_how;
    char invite_link[96];
    int qr_size;
    unsigned char qr[UI_NET_QR_MAX * UI_NET_QR_MAX];
    int paste_hint;      /* Join online: the pad's Y pastes a code or link */
    const char *toast;   /* a short note over the lobby ("Room code copied"), or NULL */
    const char *server;
    char code[8];
    int code_pos;
    /* An update: the newer release's version (the menu's banner), and on
     * UI_NET_UPDATE the step, how far the download is (0-1), and why one
     * failed or how to start again (UI_NET_UPD_NOTIFY: the release page). */
    const char *update_version;
    /* The menu: cross-save's sync at start (docs/cross-save.md), or NULL. */
    const char *sync_note;
    int update_step;
    double update_frac;
    const char *update_note;
    /* 1 when the update starts the new version itself ([update] restart =
     * 1 and the loader allows it); 0, the default, when the game quits and
     * the player starts it again. The confirm page says which. */
    int update_restarts;
    /* UI_NET_UPD_ASK: the release's notes (gdl_release_notes's lines; NULL
     * or "" for the plain page) and how far down they are scrolled, in
     * canvas units (0 to ui_net_update_scroll_max). */
    const char *update_notes;
    float update_scroll;
    /* UI_NET_ENDED: why the session ended ("The host ended the game") and
     * what to do. */
    const char *end_title, *end_line;
    /* UI_NET_REFUSED (the host couldn't let this console in: end_title and
     * end_line say why): 1 when a press goes back to the start screen, 0
     * when the game closes after it (the start screen was skipped). */
    int end_back;
    /* The room's settings (include/gdl_net.h's GdlNetRoom), on every
     * lobby: room_known 0 until a joiner has heard them. room_changed: a
     * joiner, the host changed them since it was ready. */
    int room_known, room_listed, room_locked, room_max, room_difficulty, room_mp, room_changed;
    int room_best;       /* Best connection hosts */
    char room_name[UI_NET_NAME_MAX];
    /* The host's settings panel (X in its lobby): open, and the row picked
     * (UI_NET_ROW_*). */
    int settings_open, settings_row;
    /* UI_NET_FIND: asking (0), listed (1) or failed (2, find_note says
     * why); the games, how many the server has, and the one picked. */
    int find_state, find_n, find_total, find_sel;
    UiNetGame find[UI_NET_FIND_MAX];
    const char *find_note;
    /* The menu: show the X button's "Report a problem" (docs/report.md). */
    int report_hint;
    /* The menu: no controller yet where the game can't be played without
     * one (Android), so it asks for one. */
    int no_pad;
    /* UI_NET_CONTROLS: the lines (gdl_controls_help). controls_play: the
     * page came up by itself before the first Play, and OK goes on into the
     * game. key_ok and key_back: the keyboard's keys for the page itself,
     * NULL with a controller. */
    const GdlControlsHelp *controls;
    int controls_n, controls_play;
    const char *key_ok, *key_back;
} UiNet;

/* The settings panel's rows for this lobby, in order: n of them into rows
 * (UI_NET_ROWS at most). The listing and the name are online only. */
int ui_net_room_rows(const UiNet *s, int *rows);

/* The invite panel's link and QR code for this room: link "" where there is
 * no invite page (the code alone). Made once a link. */
void ui_net_invite(UiNet *s, const char *link);

void ui_net_draw(UiCanvas *c, const UiNet *s);
/* How far the update page's notes scroll (0 when they fit). */
float ui_net_update_scroll_max(UiCanvas *c, const UiNet *s);

/* The band shown over the game while a frame waits for another console:
 * text ("Waiting for player 2") and line (more, or ""), on a canvas of
 * UI_NET_NOTICE_W x UI_NET_NOTICE_H. */
#define UI_NET_NOTICE_W 640.0f
#define UI_NET_NOTICE_H 96.0f
void ui_net_notice(UiCanvas *c, const char *text, const char *line, double t);

#endif
