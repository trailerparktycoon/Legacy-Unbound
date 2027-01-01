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

#include <stddef.h>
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
/* 1 when that was the room's code: the server has no such room (a letter
 * wrong, or the room closed). Join online then asks for the code again. */
int gdl_net_no_room(void);
/* The lobby's last note ("the server: no room has that code"): after a
 * gdl_net_start that failed without a refusal, why. */
const char *gdl_net_note(void);

/* Online play through the server ([net] server, docs/online.md), for the
 * next gdl_net_start: room NULL for a LAN game, "" to host online (the
 * server makes a room and its code), or the six-letter code to join. */
void gdl_net_set_online(const char *room);

/* The room's settings (docs/netplay.md, "Room settings"), the host's to
 * choose in its lobby. listed: online, the room is in the public list
 * (Find a game); otherwise only its code finds it. locked: no new players
 * (one whose place is kept, back after it left or dropped, may still come
 * in). max_players: 2-4, the host included; lowering it takes nobody out.
 * difficulty (0 Easy, 1 Medium, 2 Hard) and mp_mode (the game's Multiplayer
 * Mode: 0 shots pass through other players, 1 stun them, 2 hurt them) are
 * the game's own options, which every console takes from the host at the
 * start (gdl_net_session_prefs). name: the room's name in the public list,
 * two words and a number (gdl_net_room_name). */
typedef struct GdlNetRoom {
    int listed, locked, max_players, difficulty, mp_mode;
    unsigned name[3];
    /* Best connection hosts (docs/netplay.md, "Host migration"): mid-game,
     * at a level load, the host's place moves to the player whose links
     * are best by 20 ms or more, held 30 s. Off by default. */
    int best_host;
} GdlNetRoom;
#define GDL_NET_ROOM_NAME_MAX 40
/* "Iron Keep 27": a room name's words; never anything a player typed. */
void gdl_net_room_name(const unsigned name[3], char *out, int cap);
/* The host, in its lobby: these settings from now on. A change asks every
 * joiner to be ready again (the game they agreed to changed). */
void gdl_net_lobby_set(const GdlNetRoom *room);
/* In a session: the session's difficulty and multiplayer mode over the
 * game's own options (src/game/patches.txt, init_prefs and
 * check_prefs_loaded); nothing outside one. */
void gdl_net_session_prefs(int *difficulty, int *mp_mode);

/* Finding a game (docs/online.md, "Finding a game"): the public rooms of
 * this build on the online server, asked again every few seconds while the
 * start screen's list shows. gdl_net_browse once a pass (refresh: ask now),
 * gdl_net_browse_stop when the list closes (before joining one). */
#define GDL_NET_LIST_MAX 40
typedef struct GdlNetListed {
    char code[8];
    int players, max_players, in_game, locked, difficulty, mp_mode;
    unsigned name[3];
    int ping_ms; /* about this console's round trip to the room's host through the server; 0 unknown */
} GdlNetListed;
enum { GDL_NET_BROWSE_ASKING, GDL_NET_BROWSE_LISTED, GDL_NET_BROWSE_FAILED };
typedef struct GdlNetBrowse {
    int state;  /* GDL_NET_BROWSE_*; LISTED stays while a new ask is out */
    int total;  /* public rooms of this build on the server */
    int n;      /* of them in rooms[] */
    GdlNetListed rooms[GDL_NET_LIST_MAX];
    char note[160]; /* FAILED: why */
} GdlNetBrowse;
void gdl_net_browse(GdlNetBrowse *b, int refresh);
void gdl_net_browse_stop(void);
/* The first open room of a list (in its lobby, not closed, not full): its
 * index, or -1. */
int gdl_net_browse_open(const GdlNetBrowse *b);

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
    /* The lobby's roster (docs/netplay.md, "The lobby"), the same on every
     * console: the ports in, the ready ones (a joiner marks itself ready;
     * the host's Start waits for every joiner), and each joiner's loss to
     * the host in % (-1 not known). path[] is GDL_NET_PATH_* online, or
     * GDL_NET_PATH_LAN. */
    unsigned in_mask, ready_mask;
    int loss[4];
    int all_ready;  /* the host: every joiner is ready (Start can begin) */
    int ready;      /* a joiner: this console is ready */
    /* Rollback (docs/rollback.md): 1 the session runs it, 2 this console
     * asked for it but one in the session has it off (a Switch, another
     * build), so it runs in lockstep; 0 not asked for. */
    int rollback;
    /* The room's settings (GdlNetRoom): the host's own, or as a joiner last
     * heard them; room_known 0 until a joiner has. */
    GdlNetRoom room;
    int room_known;
    /* A joiner: the host changed the settings since this one marked itself
     * ready (it is asked again). */
    int room_changed;
    /* The mesh (docs/netplay.md, "The mesh"): mesh_ping[i][k], joiner port
     * i's round trip to joiner port k in ms as i measured it (its own row
     * here; the others' as the host passes them on), -1 not known, -2
     * online with no direct path (its pads come only with the host's). */
    int mesh_ping[4][4];
    /* A joiner: it asks again by itself, because the host left while it was
     * joining a game under way. */
    int again;
} GdlNetLobby;
/* From the lobby hook: a joiner marks itself ready (1) or not (0); the host
 * removes the joiner at game port `port` (1-3) from its lobby, for the
 * room's life. */
void gdl_net_lobby_ready(int ready);
void gdl_net_lobby_remove(int port);
/* Signal bars for a link, 0-4 (net_wire.h's netw_bars): 0 not known. */
int gdl_net_bars(int ping_ms, int loss_pct);
enum { GDL_NET_KEEP, GDL_NET_CANCEL, GDL_NET_BEGIN };
/* An online link's path: still trying a direct one, direct, or through the
 * server. */
enum { GDL_NET_PATH_TRYING, GDL_NET_PATH_DIRECT, GDL_NET_PATH_RELAYED, GDL_NET_PATH_LAN };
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
/* The session's movies (net_sim.h, the host's GDL_MOVIES as every console
 * takes it): "skip", "1", or a list of names; NULL outside a session. */
const char *gdl_net_movies(void);

/* Set by the game layer (src/game/entry.c) to gdl_statehash_now. */
extern uint64_t (*gdl_net_hash)(void);
/* Set by the game layer to src/game/canon.c's (include/gdl_canon.h): the
 * live copy's canonical images, put back, and their hash. */
extern size_t (*gdl_net_image)(uint64_t frame, unsigned char **out);
extern int (*gdl_net_image_put)(const void *buf, size_t len);
extern uint64_t (*gdl_net_image_hash)(const void *p, size_t n);
extern size_t (*gdl_net_image_digest)(const void *img, size_t len, unsigned char **out);
extern size_t (*gdl_net_image_delta)(const void *img, size_t len, const void *digest, size_t dlen,
                                     unsigned char **out, uint64_t *expect);
extern size_t (*gdl_net_image_apply)(const void *own, size_t olen, const void *delta, size_t dlen,
                                     unsigned char **out);
/* rollback.c: the live copy's point (0 none), and its frame end there
 * (settled: every pad up to it final and the frames up to it ran on them);
 * 1 when this console's game is the host's now. */
extern uint32_t gdl_net_copy_at;
int gdl_net_copy_point(uint32_t f, int settled);
/* Set by the game layer to gdl_statehash_write_dump: every hashed field to
 * a file, written on each console when a desync stops the session. */
extern void (*gdl_net_dump)(const char *path, uint64_t frame);
/* Set by the game layer to gdl_report_inputs_append (gdl_report.h): the
 * session's inputs from frame 0 at the end of that dump, so a report
 * lets the session be played again on any build (docs/netplay.md, "A
 * desync report"). */
extern int (*gdl_net_inputs)(const char *dump, const unsigned char *gdll, size_t n, uint32_t first, uint32_t last,
                             const char *none_why, char *said, size_t saidn);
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
/* Words for this console's player over the game for a few seconds, through
 * gdl_net_notice_hook (a character that couldn't be saved). The game isn't
 * told: what it does must be the same on every console. */
void gdl_net_say(const char *text, const char *line);
/* Set by the start screen: the session ended because another console left
 * (title "The host ended the game", "You were removed by the host",
 * "Connection lost"; line what else is known). Shown until the player
 * presses a button; then gdl_net_title_hook. */
extern void (*gdl_net_end_hook)(const char *title, const char *line);
/* Set by the start screen (src/game/net_title.c): back to the start screen
 * once a session is over on this console (the host ended it, this console
 * left, was removed or lost the link). net.c has closed its socket and left
 * the room first (gdl_net_close). Starts the game again at its start
 * screen, so nothing of the game or the session is left over; never
 * returns. Where it can't, it exits with `code`. next: NULL for the start
 * screen, or where the next run goes instead, as a GDL_NET_THEN item
 * ("host-online;GDL_NET_KEEP_ROOM=...": a host back in its lobby).
 * Unset, net.c exits. */
extern void (*gdl_net_title_hook)(int code, const char *next);
/* Quick chat (docs/netplay.md, "Quick chat"): set by the game layer
 * (src/game/quick_chat.c). Called once for each message said in the
 * session, this console's own included: port is the game port (0-3) of
 * the player who said it, phrase 0-4 (gdl_net_chat_phrase). Called from
 * gdl_net_frame, outside the game's state; the game layer only draws it. */
extern void (*gdl_net_chat_hook)(int port, int phrase);
/* A phrase's text ("Need food!"), NULL out of range. */
const char *gdl_net_chat_phrase(int phrase);
/* A player left, lost the connection or came mid-game (docs/netplay.md,
 * "Who everyone is waiting for"): set by the game layer
 * (src/game/quick_chat.c), which shows it as it shows quick chat. Called
 * once on every other console: port is that player's game port (0-3).
 * Called between frames, before the game runs the first frame without a
 * player who is gone, so the hero is still in its memory; the game layer
 * only draws it. A joiner works out left or lost by itself (net_who.h). */
enum { GDL_NET_LEFT = 1, GDL_NET_LOST, GDL_NET_JOINED };
extern void (*gdl_net_player_hook)(int port, int what);
/* "left the game", "lost the connection", "joined the game"; NULL for
 * anything else. */
const char *gdl_net_player_words(int what);

/* Closes the session's socket and leaves the online room (once); with
 * keep_room the room stays (the host goes back to its lobby). */
void gdl_net_close(int keep_room);
/* Online: the code of the last room this console was in ("" when none),
 * for Join online to fill in again. */
const char *gdl_net_room_code(void);

/* src/platform/xdk/xapi/pad.c: this console's player's pad now (pad 0 and
 * the keyboard, or port 0 of GDL_PAD_SCRIPT). */
void gdl_pad_local_state(GdlNetPad *st);
/* On the start screen's top menu: whether Android's own Back, alone, asks
 * to leave the app (gdl_system_back_leave). Always 0 elsewhere. */
int gdl_pad_system_back_leave(uint64_t *armed, int pressed);

#ifdef __cplusplus
}
#endif

#endif
