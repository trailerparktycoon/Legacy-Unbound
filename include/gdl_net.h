/* LAN netplay: input lockstep between consoles (docs/netplay.md).
 *
 * Every console runs the whole game. Each frame the consoles swap their
 * local player's pad, and every console steps the same frame with the same
 * four pads, so the games stay the same without sending any game state.
 * The host gathers each joiner's pad and sends every console the merged
 * pads of each frame (a star, so a dropped player is dropped at the same
 * frame everywhere). A pad pressed on frame N is played on frame N + delay,
 * which hides the round trip. Every 30 frames the joiners send the hash of
 * their game state (src/game/statehash.c) and the host compares it. */
#ifndef GDL_NET_H
#define GDL_NET_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One pad's state, as XInputGetState gives it. */
typedef struct GdlNetPad {
    uint16_t buttons;
    uint8_t analog[8];
    int16_t lx, ly, rx, ry;
} GdlNetPad;

/* GDL_NET=host or join (gdl.ini [net] mode): 1 when this run is a netplay
 * session. Known from gdl_config_load on, before the session starts. */
int gdl_net_configured(void);
/* 1 once the session has started (gdl_net_start returned with players). */
int gdl_net_active(void);

/* Turns a session on for this run (1 host, 2 join) after gdl_config_load,
 * as GDL_NET does: the fixed clock, no in-between frames, no vsync. Only
 * before the game's first frame. */
void gdl_net_configure(int mode);

/* From main, after gdl_platform_init and before the game's first frame:
 * the lobby. The host waits for players (and sends them its saves), a
 * joiner finds the host and waits for the start. Returns 0 to play (in a
 * session, or alone when netplay is off or failed), or 1 when the lobby
 * hook cancelled it (netplay is off again then). */
int gdl_net_start(void);

/* Why the last gdl_net_start couldn't join, as a title for the screen
 * ("The host is on a different version"), with what to do in *line; NULL
 * when it joined or failed for another reason (no host found, the player
 * backed out). src/game/net_screen.c shows it until a button is pressed. */
const char *gdl_net_refused(const char **line);

/* Online play through the server ([net] server, docs/online.md), for the
 * next gdl_net_start: room NULL for a LAN game, "" to host online (the
 * server makes a room and its code), or the six-letter code to join. */
void gdl_net_set_online(const char *room);

/* What the lobby is doing, for a screen to show (src/game/net_screen.c). */
enum { GDL_NET_LOOKING = 1, GDL_NET_JOINING, GDL_NET_WAITING, GDL_NET_STARTING };
typedef struct GdlNetLobby {
    int mode;       /* 1 host, 2 join */
    int stage;      /* GDL_NET_LOOKING (joiner, no host yet) ... STARTING */
    int players;    /* in the session so far, the host included */
    int you;        /* this console's player number, 1-4; 0 until it is in */
    char where[64]; /* host: this console's address; joiner: the host's */
    char note[160]; /* the last thing that happened, as the log has it */
    int online;     /* through the server: where is the room code */
    int path[4];    /* online, each player's link: GDL_NET_PATH_* (the host's
                     * to each joiner; a joiner's own to the host) */
    char code[8];   /* online: the room's code (the joiner's, as typed) */
    int ping[4];    /* each joiner's round trip to the host in ms (the 90th
                     * percentile of the last 20 pings), -1 not known yet; a
                     * joiner has its own and the host's (the same) */
    int delay;      /* the delay the game starts with, as known so far; 0 none */
    int delay_auto; /* 1: picked from the pings; 0: [net] delay set */
} GdlNetLobby;
enum { GDL_NET_KEEP, GDL_NET_CANCEL, GDL_NET_BEGIN };
/* An online link's path: still trying a direct one, direct, or through the
 * server. */
enum { GDL_NET_PATH_TRYING, GDL_NET_PATH_DIRECT, GDL_NET_PATH_RELAYED };
/* Called every few milliseconds in the lobby, when set. Returns
 * GDL_NET_KEEP, GDL_NET_CANCEL (back out) or, on the host, GDL_NET_BEGIN
 * (start with the players in). Unset, the host starts on START or when
 * GDL_NET_PLAYERS are in. */
extern int (*gdl_net_lobby_hook)(const GdlNetLobby *lobby);

/* From gdl_platform_end_frame, after the clock moved on to frame N: sends
 * this console's pad for frame N + delay, waits until every pad of frame N
 * is known, and holds the frame to the game's 34 ms. */
void gdl_net_frame(void);

/* The Switch woke from sleep (src/platform/sdl/platform.c): its Wi-Fi was
 * down, so the next pass of the session makes a new socket and goes
 * through the reconnect (docs/online.md). Safe to call any time. */
void gdl_net_wake(void);

/* The current frame's merged pads: whether port 0-3 has a player, and
 * its pad. */
int gdl_net_port_connected(int port);
void gdl_net_port_state(int port, GdlNetPad *st);
/* The game port this console's player has (0 for the host). */
int gdl_net_local_port(void);

/* Movies in a session (src/platform/movie/play.c, docs/movies.md). The
 * movie loop's passes are lockstep frames like the game's, so every console
 * reads the same pads in them: a skip by any player ends the movie on every
 * console at the same frame. A movie's own end is not the same frame
 * everywhere (one console may not have the file, or skip movies), so each
 * console marks itself done and the movie is over on the frame whose
 * merged pads say every player is: the pads' top bits (GDL_NET_MOVIE_BITS,
 * never seen by the game) carry the number of the movie this console is
 * done with. gdl_net_movie_begin as a movie starts (every console calls it
 * for every movie, playing it or not), gdl_net_movie_done once it ended
 * here (or at once, when this console doesn't play it),
 * gdl_net_movie_all_done each pass (1 on the same frame on every console),
 * gdl_net_movie_end after. */
#define GDL_NET_MOVIE_SHIFT 12
#define GDL_NET_MOVIE_BITS 0xF000u
void gdl_net_movie_begin(void);
void gdl_net_movie_done(void);
int gdl_net_movie_all_done(void);
void gdl_net_movie_end(void);

/* Set by the game layer (src/game/entry.c) to gdl_statehash_now. */
extern uint64_t (*gdl_net_hash)(void);
/* Set by the game layer to gdl_statehash_write_dump: every hashed field to
 * a file, written on each console when a desync stops the session. */
extern void (*gdl_net_dump)(const char *path, uint64_t frame);
/* Set by the game layer to gdl_audio_dry_count (audio/mix.c, gdl_platform.h):
 * the session stats count the times the sound ran dry. */
extern unsigned long (*gdl_net_audio_dry)(void);
/* Set by the start screen (src/game/net_screen.c): shown when a desync
 * stops the session (frame: the first that differed; report: this
 * console's dump, or ""), until the player leaves; then the game exits. */
extern void (*gdl_net_desync_hook)(unsigned frame, const char *report);

/* Set by the start screen: while a frame waits for another console, from
 * half a second on, a few times a second. text says who it waits for
 * ("Waiting for player 2"), line what else is known (the link was lost),
 * or "". Drawn over the game's last frame; the next frame replaces it. */
extern void (*gdl_net_notice_hook)(const char *text, const char *line);
/* Set by the start screen: the session ended because another console left
 * (title "The host ended the game", line what to do). Shown until the
 * player presses a button; then the game exits (back to the system's
 * menu; returning to the start screen mid-game is a later step). */
extern void (*gdl_net_end_hook)(const char *title, const char *line);

/* src/platform/xdk/xapi/pad.c: this console's player's pad now (pad 0 and
 * the keyboard, or port 0 of GDL_PAD_SCRIPT). */
void gdl_pad_local_state(GdlNetPad *st);

#ifdef __cplusplus
}
#endif

#endif
