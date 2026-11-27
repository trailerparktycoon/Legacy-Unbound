/* The game's start screen (src/game/net_screen.c): Play, or a LAN game to
 * host or join, and the lobby while the consoles gather. Drawn in the
 * launcher's look, in software, on a 960 x 540 canvas. */
#ifndef UI_NET_HEADER
#define UI_NET_HEADER

#include "ui_draw.h"

#define UI_NET_W 960.0f
#define UI_NET_H 540.0f

enum { UI_NET_MENU, UI_NET_LOBBY, UI_NET_DESYNC, UI_NET_ENDED, UI_NET_UPDATE, UI_NET_CODE, UI_NET_REFUSED };
enum { UI_NET_PLAY, UI_NET_HOST, UI_NET_JOIN, UI_NET_HOST_ONLINE, UI_NET_JOIN_ONLINE, UI_NET_ITEMS };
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
    const char *server;
    char code[8];
    int code_pos;
    /* An update: the newer release's version (the menu's banner), and on
     * UI_NET_UPDATE the step, how far the download is (0-1), and why one
     * failed or how to start again (UI_NET_UPD_NOTIFY: the release page). */
    const char *update_version;
    int update_step;
    double update_frac;
    const char *update_note;
    /* UI_NET_ENDED: why the session ended ("The host ended the game") and
     * what to do. */
    const char *end_title, *end_line;
    /* UI_NET_REFUSED (the host couldn't let this console in: end_title and
     * end_line say why): 1 when a press goes back to the start screen, 0
     * when the game closes after it (the start screen was skipped). */
    int end_back;
} UiNet;

void ui_net_draw(UiCanvas *c, const UiNet *s);

/* The band shown over the game while a frame waits for another console:
 * text ("Waiting for player 2") and line (more, or ""), on a canvas of
 * UI_NET_NOTICE_W x UI_NET_NOTICE_H. */
#define UI_NET_NOTICE_W 640.0f
#define UI_NET_NOTICE_H 96.0f
void ui_net_notice(UiCanvas *c, const char *text, const char *line, double t);

#endif
