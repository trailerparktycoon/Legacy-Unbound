/* LAN netplay: input lockstep over UDP (include/gdl_net.h, docs/netplay.md).
 *
 * The host gathers each joiner's pad, frame by frame, and sends every
 * joiner the merged pads of all four ports once it has them all. A
 * console runs frame N only when it has frame N's merged pads, so every
 * console steps the same frames with the same pads. A pad read at frame N
 * is played at frame N + delay, so a round trip of up to `delay` frames
 * costs no waiting. Packets carry every pad the other side hasn't
 * acknowledged yet, so a lost packet costs nothing but the next one.
 *
 * Before the first frame, the lobby: a joiner finds the host (a broadcast
 * on the LAN, or an address), says hello with its build, and the host
 * gives it a port and the session key. At the start the host sends the
 * session's saves as checked fixed-size records (savestore.h), never
 * files; every console plays from them in memory, so all read the same
 * characters.
 *
 * Packets (net_wire.h): protocol 2's header names the sender's port and
 * carries the session key, so a console is known by those, not by its
 * address; when a joiner's address changes (a router's NAT moved it), the
 * host follows it. Every datagram fits in NETW_MAX (1,200) bytes. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET sock_t;
#define BAD_SOCK INVALID_SOCKET
#define close_sock closesocket
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
#else
#include <arpa/inet.h>
#include <dirent.h>
#include <netdb.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
typedef int sock_t;
#define BAD_SOCK (-1)
#define close_sock close
#endif

#include "gdl_net.h"
#include "gdl_own_path.h"
#include "gdl_platform.h"
#include "gdl_server.h"
#include "net_chat.h"
#include "net_log.h"
#include "net_resume.h"
#include "net_sim.h"
#include "net_who.h"
#include "net_wire.h"
#include "savestore.h"
#include "xapi_internal.h"

#include <SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef GDL_NET_BUILD
#define GDL_NET_BUILD "unknown"
#endif

#define DEFAULT_PORT 47474
#define PORTS NETW_PORTS
#define RING 256           /* frames kept, a power of two */
#define WINDOW 16          /* frames per packet at most (and NETW_MAX bytes) */
#define FRAME_US 34000u    /* MBEndFrame's 34-tick frame */
#define HASH_EVERY 30u     /* frames between state hashes */
#define HASHES 16          /* hashes the host keeps */
#define CHUNK NETW_CHUNK   /* save blob bytes per packet */
#define BLOB_MAX GDL_STORE_MAX
#define STALL_US 500000u   /* a frame waiting this long says so on screen */
#define LOST_US 2000000u   /* silence before a link counts as lost */
#define START_GRACE_US 10000000u /* the same before the other side's first frame (it may be loading) */
/* The delay from the pings: the host pings each joiner every PING_EVERY_US
 * in the lobby and keeps the last PINGS round trips; the start waits until
 * each joiner has them (or PING_WAIT_US after it came in). */
#define PING_EVERY_US 100000u
#define PINGS 20
#define PING_WAIT_US 6000000u
#define DELAY_MIN 2
#define DELAY_MAX 8
#define NO_PING_US 200000u /* a joiner whose pings never came back counts as this */
#define REINTRO_EVERY_US 5000000u /* online, a lost link asks the server again this often */

typedef NetBuf Buf;
#define p8 netw_p8
#define p16 netw_p16
#define p32 netw_p32
#define p64 netw_p64
#define pbytes netw_pbytes
#define g8 netw_g8
#define g16 netw_g16
#define g32 netw_g32
#define g64 netw_g64
#define ppad netw_ppad
#define gpad netw_gpad

uint64_t (*gdl_net_hash)(void);
size_t (*gdl_net_image)(uint64_t frame, unsigned char **out);
int (*gdl_net_image_put)(const void *buf, size_t len);
uint64_t (*gdl_net_image_hash)(const void *p, size_t n);
size_t (*gdl_net_image_digest)(const void *img, size_t len, unsigned char **out);
size_t (*gdl_net_image_delta)(const void *img, size_t len, const void *digest, size_t dlen, unsigned char **out,
                              uint64_t *expect);
size_t (*gdl_net_image_apply)(const void *own, size_t olen, const void *delta, size_t dlen, unsigned char **out);
void (*gdl_net_dump)(const char *path, uint64_t frame);
int (*gdl_net_inputs)(const char *dump, const unsigned char *gdll, size_t n, uint32_t first, uint32_t last,
                      const char *none_why, char *said, size_t saidn);
void (*gdl_net_desync_hook)(unsigned frame, const char *report);
void (*gdl_net_notice_hook)(const char *text, const char *line);
void (*gdl_net_end_hook)(const char *title, const char *line);
/* gdl_net_say's words, over the game until then. */
static struct {
    char text[64], line[96];
    uint64_t until_us;
} tell;
void (*gdl_net_title_hook)(int code, const char *next);
void (*gdl_net_chat_hook)(int port, int phrase);
void (*gdl_net_player_hook)(int port, int what);
static char report_dir[1024];
int (*gdl_net_lobby_hook)(const GdlNetLobby *lobby);
static GdlNetLobby lobby;
/* Rejoining (below, "Rejoining"). */
static void rejoin_drop(int i, int removed);
static void rejoin_refuse(const NetHeader *h, const struct sockaddr_in *from);
static const char *rejoin_handoff(int all_leave);
static int rejoin_restore(void);
static int rejoin_seat(const struct sockaddr_in *from);
static void late_out_places(void);
static void rejoin_lobby_tick(void);
/* Joining mid-game (below, "Joining mid-game"). */
static void late_tick(void);
static int late_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from);
static void late_seat_ack(int i, Buf *in);
static void seat_recv(Buf *in);
static void room_tick(void);
static void room_resend(void);
/* The room's settings (below, "The room's settings"). */
static GdlNetRoom room_set;
static unsigned room_serial;     /* the host's; a joiner's, as last heard */
static int room_serial_known;    /* a joiner: heard one */
static int room_in_game;         /* the host: its game started (the server's list says so) */
static int room_server_sent;     /* the host: tries of the current settings so far */
static uint64_t room_server_us;  /* ... the last one */
static int sess_difficulty = -1, sess_mp = -1; /* the session's (T_START); -1 the game's own options */
static void room_put(Buf *o);
static void room_get(Buf *in);

typedef struct Merged {
    uint32_t frame;
    int final;
    uint8_t mask;
    GdlNetPad pad[PORTS];
} Merged;

/* A joiner, on the host, by its game port. */
typedef struct Peer {
    int used, dropped;
    uint32_t drop_frame;
    struct sockaddr_in addr;
    uint64_t heard_us;
    int lost;              /* nothing heard for LOST_US */
    uint32_t have_through; /* its pads the host has, every frame up to here */
    int lead;              /* frames its pads came ahead of need, at the frame's start */
    GdlNetPad in[RING];
    uint32_t acked;        /* merged frames it has, up to here */
    uint32_t blob_next;    /* first chunk it still needs */
    int playing;           /* sent pads, so it has the start */
    uint32_t hash_frame;   /* its last state hash */
    uint64_t hash;
    int hash_done;
    /* Resyncing (below, "Resyncing"): the last frame its hash matched; the
     * state of a resync asked of it (RS_*), the ask's serial (1-15), the
     * matched frame it goes back to, the hash frames from then on it
     * resent after, and the frame it has to be back in step by. */
    uint32_t last_match;
    int differs;           /* its last compared hash differed */
    int rs_state;
    unsigned rs_serial;
    uint32_t rs_from, rs_after, rs_deadline, rs_last_ok;
    uint32_t rtt[PINGS];   /* the last round trips, us */
    uint8_t rtt_clean[PINGS]; /* that one waited in neither console's socket */
    unsigned rtt_n, rtt_at;
    int rtt_path;          /* online: the link's path they were measured on */
    uint32_t ping_seq;
    uint64_t last_ping, in_us; /* the last ping; when it came in */
    uint64_t sent_us;          /* the host's last T_MERGED (or start) to it (relay_gap_us) */
    uint32_t sent_final;       /* and final_through then */
    /* The lobby: it marked itself ready (T_READY); its last 64 pings, when
     * each went and whether its pong came, for the loss. */
    int ready;
    /* Its own characters (T_CHARS): the chunks so far, and done once whole
     * and checked (with none if they weren't). */
    uint32_t up_len, up_next, up_chunks;
    int chars_done, nchars;
    int rollback;          /* its sim settings have rollback=1 (net_sim.c) */
    int rollback_window;   /* and its window (rollback_window) */
    uint64_t ping_sent[64];
    uint8_t ping_back[64];
    /* The mesh: its round trip to each other joiner, as its T_READY said
     * (ms, -1 not known); mesh_heard once one came. */
    int mesh_ms[PORTS];
    int mesh_heard;
    int knows;             /* its last T_INPUT's NETW_KNOWS_*: 0 none came yet, -1 an older build's */
    /* Joined mid-game (below, "Joining mid-game"): its first frame (0 for
     * a player from the start), and 1 until its first pads say it heard
     * when. */
    uint32_t join_frame;
    int late_go;
} Peer;

static int mode; /* 0 off, 1 host, 2 join */
/* Host migration (below, "Host migration"): the port the host plays (0
 * until a takeover), the takeovers so far (the term, in T_MERGED and
 * T_MIGRATE), and where the takeover stands on this console. */
static unsigned host_port;
static unsigned term;
static struct {
    int on;                   /* the host is gone here: voting or claiming */
    unsigned gone;            /* ports gone for good (old hosts) */
    unsigned skip;            /* claimants that went quiet: not chosen again, still counted for the quorum */
    unsigned votes;           /* ports that said the host is gone (for term + 1) */
    unsigned acked;           /* the claimant: ports that answered its claim */
    uint32_t ack_ft[4];       /* ... each one's last final frame */
    int cand;                 /* the port claiming the host's place, -1 none yet */
    uint64_t since_us, last_us, cand_us;
    uint64_t heard_us[4];     /* the last packet from each joiner (the mesh, T_MIGRATE) */
    uint64_t said_until_us;   /* "Player N is the host now" over the game until then */
    char said[80];
    struct sockaddr_in old_addr; /* the new host: the old one, told it was replaced */
    uint64_t old_until_us, old_told_us;
    int small_said;           /* the claimant said it has too few answers */
    int silent;               /* the host went silent (it counts for the quorum), not said goodbye */
    uint64_t vote_us[4];      /* each port's last VOTE or CLAIM: a vote not said again lately is withdrawn */
    uint32_t vote_ft[4];      /* ... and its last final frame then */
    int handoff_to;           /* the host's HANDOFF heard: the port it hands its place to, + 1 (0 none) */
    int answered;             /* this console answered cand's claim with its last final frame */
    unsigned alone;           /* the old host (a bit) this console goes on without, alone: it may play on too */
    unsigned handed;          /* the new host: the old one (a bit), when that one gave its place up and plays on */
} mig = {0, 0, 0, 0, {0}, -1};
/* Best connection hosts (below, "Host migration"): the host's handover in
 * progress (to: the port, ft: the last frame it merges, acked: each port's
 * merged frames), and the candidate held so far. */
static struct {
    int on, to;
    uint32_t ft, acked[4];
    uint64_t sent_us;
    int cand;
    uint32_t cand_since;      /* the frame the candidate was first found better (the hold counts game frames) */
    int done_here;            /* moved in this lockstep stretch (a load): once */
    unsigned test_ms[4];      /* GDL_NET_BEST_TEST: the host counts its links to these ports this much slower (tests) */
    unsigned hold_s;          /* GDL_NET_BEST_HOLD: seconds held before a move (30) */
} hand = {0, -1, 0, {0}, 0, -1, 0, 0, {0}, 30};
static struct sockaddr_in first_host_addr; /* a joiner: the host's address at the start (a LAN) */
static int active;
static sock_t sock = BAD_SOCK;
static uint16_t udp_port = DEFAULT_PORT;
static uint64_t key;              /* the session key: the host's, given in the welcome */
static unsigned my_peer = NETW_NO_PEER; /* this console's port in the header */
static unsigned delay = 2;
static int delay_auto = 1; /* [net] delay = auto: the host picks it from the pings */
/* GDL_NET_CUT=frame:ms[:direct] (tests): from that frame on, for ms of real
 * time, nothing goes in or out (with :direct, only what goes straight
 * between consoles; the server's path stays). GDL_NET_REBIND=frame: a new
 * socket at that frame, as after the Switch wakes. */
static uint32_t cut_frame, rebind_frame;
static unsigned cut_ms;
static int cut_direct;
static uint64_t cut_until_us;
static volatile int wake_pending;
static uint64_t timeout_us = 20000000u;
static int desync_stop;
static int pace = 1; /* GDL_NET_PACE=0: no 34 ms hold (tests) */
static uint32_t desync_frame = UINT32_MAX;
static int desync_told;
static unsigned checks_ok;
static size_t biggest[32]; /* the largest datagram sent, by type */

static Merged merged[RING];
static uint32_t final_through; /* every merged frame up to here is known */
static uint8_t start_mask;
static int local_port;
static uint64_t deadline_us;
static uint64_t last_send_us;
/* GDL_INTERPOLATE: the frame's hold shows the game's own frame (held at the
 * frame end, the one in between shown) at this time, half a frame after
 * the frame end and never past the hold's end. */
static uint64_t mid_at_us;

/* The held frame, once its time comes; how long the hold's next wait may
 * be so that it isn't late. */
static uint64_t mid_frame(uint64_t t, uint64_t wait)
{
    if (!mid_at_us)
        return wait;
    if (t >= mid_at_us) {
        mid_at_us = 0;
        gdl_timer_mid_frame_now();
        return wait;
    }
    return mid_at_us - t < wait ? mid_at_us - t : wait;
}

/* Host. */
static Peer peers[PORTS];
static GdlNetPad own[RING];
static uint32_t own_through;
static struct {
    uint32_t frame;
    uint64_t hash;
} hashes[HASHES];
static unsigned char *blob;
static uint32_t blob_len, blob_chunks;
static uint64_t blob_hash;
/* A console's own characters on their way to the host (T_CHARS): "GDLU",
 * how many, then the records. */
#define UP_MAX (5u + GDL_CHAR_SLOTS * GDL_CHAR_RECORD)
static unsigned char up_got[PORTS][UP_MAX]; /* the host: each joiner's */

/* Joiner. */
static struct sockaddr_in host_addr;
static uint64_t host_heard_us;
static int host_lost;
static unsigned host_bye; /* the host's T_BYE reason, 0 while it plays */
static uint64_t final_us; /* when the last frame became final here */
/* Players on their way out whose reason this console knows, by port: the
 * host's drops, a host that was replaced. went_lost: of them, those who
 * lost the connection. */
static unsigned went_known, went_lost;
static int host_gone_stop; /* the host stopped on a desync before this frame's pads came */
static GdlNetPad mine[RING];
static uint32_t input_through, host_acked;
static uint32_t pend_hash_frame;
static uint64_t pend_hash;
/* The light time sync: how far ahead of need this console's pads reach
 * the host (the host says, in each T_MERGED) and the host's merged pads
 * reach here, averaged (x256); the hold each frame changes by sync_us
 * until the two are about even. Game time is never touched. */
static int host_lead;
static int32_t avg_there, avg_here;
static int sync_us, sync_said;
static int sync_on = 1; /* GDL_NET_SYNC=0: no time sync (tests) */
static int skew_us; /* GDL_NET_SKEW_US: a clock this much slow a frame (tests) */
/* GDL_NET_BEAT_US=us[:every] (tests): every `every`th frame (2) takes this
 * much longer before its pads are read, as the Switch's 30 Hz frames do
 * against its 60 Hz display. */
static unsigned beat_us, beat_every = 2;

/* Session stats (docs/netplay.md, "Session stats"): how often and how long
 * frames waited for pads past their time, the gaps between frames, the
 * delay, the round trip and the sound running dry. Said every 900 frames
 * and at the end, and the end's added to <user>/netplay-stats.txt, so a
 * real session leaves evidence without GDL_LOG. GDL_NET_WAITLOG=<file>
 * (tests) writes every frame: frame, wait us, gap us, leads, time sync. */
unsigned long (*gdl_net_audio_dry)(void);
static struct {
    uint64_t start_us, last_us;
    uint32_t first, frames;
    uint32_t waits, waits_big; /* frames that waited over 1 ms; of them, over 34 ms */
    uint64_t wait_us, wait_max_us;
    uint32_t hitches;          /* gaps between frames over 50 ms */
    uint64_t gap_max_us;
    uint32_t gaps[64];         /* gaps by ms, 63+ in the last */
    int sync_min, sync_max;
    unsigned delay_start, raises;
    uint32_t rtt_us;           /* the host's last ping for the delay (worst joiner) */
    unsigned long dry_start;
    int said_end;
} ss;
static FILE *wait_log;
static void stats_end(void);

/* The delay raised mid-session (docs/netplay.md, "Raising the delay"): when
 * frames keep waiting for pads, the host raises the delay a frame, from a
 * frame no merged pads have gone out for yet, and every T_MERGED says so;
 * a console can't run that frame without having heard. At it, each console
 * plays its last pad once more for the new frame between, so nothing waits
 * and the pads stay the same everywhere. GDL_NET_RAISE: the most it goes
 * to (0: never). */
static unsigned raise_max;
static uint32_t raise_frame; /* from this frame on, raise_to */
static unsigned raise_to;
static uint32_t rw_start;    /* the host's window of waits */
static unsigned rw_waits;
static uint64_t rw_wait_us;
#define RAISE_WINDOW 300u      /* frames (10 s) */
#define RAISE_WAIT_US 100000u  /* waits in a window that raise the delay */
#define RAISE_COOL 300u        /* frames after a raise before waits count again */
#define RAISE_SETTLE 90u       /* rollback: frames after a lockstep stretch (a load) before waits count */
static int raise_setting;      /* GDL_NET_RAISE: -1 auto, 0 never, else the most */

/* Time and logs ------------------------------------------------------------ */

static uint64_t now_us(void)
{
    static uint64_t freq;
    if (!freq)
        freq = SDL_GetPerformanceFrequency();
    return gdl_ticks_us(SDL_GetPerformanceCounter(), freq);
}

void gdl_net_say(const char *text, const char *line)
{
    snprintf(tell.text, sizeof(tell.text), "%s", text);
    snprintf(tell.line, sizeof(tell.line), "%s", line);
    tell.until_us = now_us() + 6000000u;
}

static void say(const char *fmt, ...)
{
    va_list ap;
    printf("gdl: net: ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    va_start(ap, fmt);
    vsnprintf(lobby.note, sizeof(lobby.note), fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

/* Text out of a packet, before it is logged or shown: anything but
 * printable ASCII (a new line, a terminal's escape) becomes "_". */
static void plain(char *s)
{
    for (; *s; s++)
        if ((unsigned char)*s < 32 || (unsigned char)*s > 126)
            *s = '_';
}

/* Why the last gdl_net_start couldn't join, for the start screen to say
 * (gdl_net_refused): the host has another build, no room for this
 * console, the online server at its limits, or this network at its share
 * of them; or the server has no such room, says nothing, or closed the room
 * this console was in. 0 when it joined, or failed for another reason. */
enum { REFUSED_NONE, REFUSED_BUILD, REFUSED_FULL, REFUSED_BUSY, REFUSED_NETWORK, REFUSED_HOST_LEFT, REFUSED_PLAYING,
       REFUSED_REMOVED, REFUSED_SETTING, REFUSED_OLD_GAME, REFUSED_OLD_SERVER, REFUSED_LOCKED, REFUSED_NO_ROOM,
       REFUSED_NO_ANSWER, REFUSED_GONE, REFUSED_MY_ROOM_GONE, REFUSED_SLOW_DOWN, REFUSED_ROOMS, REFUSED_KEPT,
       REFUSED_LOST };
static int refused;
static char refused_line[200]; /* REFUSED_SETTING's, naming the setting; REFUSED_KEPT's, the minutes */
static int refused_online; /* the refusal came online (the text names the room code) */

static void refuse(int why)
{
    refused = why;
}

const char *gdl_net_refused(const char **line)
{
    const char *title = NULL, *l = NULL;
    if (refused == REFUSED_BUILD) {
        title = "The host is on a different version";
        l = "Both consoles need the same version of the game. Update both and try again.";
    } else if (refused == REFUSED_FULL) {
        title = "The game is full";
        l = "The host already has as many players as its room takes.";
    } else if (refused == REFUSED_LOCKED) {
        title = "The host closed this game";
        l = "It takes no new players for now. Players who were in it can still come back.";
    } else if (refused == REFUSED_BUSY) {
        title = "The online server is busy";
        l = "It has as many games as it can take right now. Try again in a few minutes.";
    } else if (refused == REFUSED_NETWORK) {
        title = "Too many players on this network";
        l = "The online server takes only so many consoles from one internet connection at once.";
    } else if (refused == REFUSED_HOST_LEFT) {
        title = "The host ended the game";
        l = "The host closed its lobby before the game started.";
    } else if (refused == REFUSED_REMOVED) {
        title = "You were removed by the host";
        l = "The host took this console out of this game; it can't join it again.";
    } else if (refused == REFUSED_OLD_GAME) {
        title = "Your game is out of date";
        l = "Update to play online.";
    } else if (refused == REFUSED_OLD_SERVER) {
        title = "The online server is out of date";
        l = "It needs an update before this version of the game can play online. Try again later.";
    } else if (refused == REFUSED_SETTING) {
        title = "The host has other game settings";
        l = refused_line;
    } else if (refused == REFUSED_KEPT) {
        title = "The last place is kept for a player";
        l = refused_line;
    } else if (refused == REFUSED_LOST) {
        title = "Couldn't join the game";
        l = "The host left while this console was joining, and no one else in the game answered.";
    } else if (refused == REFUSED_PLAYING) {
        title = "The game has already started";
        l = refused_online ? "Join again once the host is back in its lobby; the room code stays the same."
                   : "Join again once the host is back in its lobby.";
    } else if (refused == REFUSED_NO_ROOM) {
        title = "That room isn't open";
        l = "Its host may have closed it. If you typed the code, check it with the host.";
    } else if (refused == REFUSED_NO_ANSWER) {
        title = "The online server doesn't answer";
        l = "Check this console's internet connection, then try again.";
    } else if (refused == REFUSED_GONE) {
        title = "The room has closed";
        l = "Its host was away for too long. Ask the host for a new code.";
    } else if (refused == REFUSED_MY_ROOM_GONE) {
        title = "Your room has closed";
        l = "The online server closes a room when its host is away for two minutes. Host online again for a new code.";
    } else if (refused == REFUSED_SLOW_DOWN) {
        title = "Too many tries";
        l = "Wait a minute, then try again.";
    } else if (refused == REFUSED_ROOMS) {
        title = "Too many rooms on this network";
        l = "The online server keeps only so many rooms open for one internet connection at once.";
    }
    if (line)
        *line = l;
    return title;
}

int gdl_net_no_room(void)
{
    return refused == REFUSED_NO_ROOM;
}

/* The sim settings (net_sim.h): this console's, and the session's (the
 * host's, from its welcome on a joiner). */
static char sim_here[NETS_MAX], sim_session[NETS_MAX];

static void sim_start(void)
{
    netsim_local(sim_here, sizeof(sim_here), gdl_setting, gdl_config.headless);
    sim_session[0] = 0;
}

const char *gdl_net_movies(void)
{
    static char v[64];
    if (!gdl_net_active() || !sim_session[0])
        return NULL;
    return netsim_get(sim_session, "movies", v, sizeof(v));
}

static uint64_t fnv(uint64_t h, const void *p, size_t n)
{
    const unsigned char *b = (const unsigned char *)p;
    while (n--)
        h = (h ^ *b++) * 0x100000001B3ull;
    return h;
}

/* A session key: the clocks and an address, well mixed. Not a secret on a
 * LAN; it keeps another session's (or a stale console's) packets out. */
static uint64_t make_key(void)
{
    uint64_t z = now_us() ^ (uint64_t)time(NULL) << 20 ^ (uint64_t)(uintptr_t)&z ^ SDL_GetPerformanceCounter() << 7;
    for (int r = 0; r < 2; r++) {
        z += 0x9E3779B97F4A7C15ull;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        z ^= z >> 31;
    }
    return z ? z : 1;
}

/* Online (docs/online.md): every packet goes through the server, in a room
 * the host made there and the joiners found by its code. The other
 * consoles get stand-in addresses, 0.0.0.<port + 1>, so the session code
 * above the sockets is the same as on a LAN. */
static int online;
static struct sockaddr_in server_addr;
static uint16_t room_handle;
static unsigned room_peer;      /* this console's place in the room */
/* The room's host's place on the server: 0, unless a takeover moved it
 * (docs/online.md, "Host migration") and the new host came back to its
 * lobby with the room. Game ports keep the host at 0, so the host's place
 * and place 0 swap at the server's edge (relay prefixes and the places in
 * control packets); in a game they are the same as the places. */
static unsigned host_place;
static unsigned swap_place(unsigned x)
{
    return x == host_place ? 0 : x == 0 ? host_place : x;
}
static uint64_t room_key;
#define RESUME_FOR_US 300000000ull
#define RESUME_HELLO_TAG 0xA7
static uint8_t resume_token[PORTS][GDL_RESUME_BYTES];
static uint64_t resume_until[PORTS];
static uint8_t resume_local[GDL_RESUME_BYTES];
static uint64_t resume_local_key; /* the room resume_local was loaded for */

/* Use an OS random source or leave rejoining disabled; never fall back to
 * the game RNG. The local prototype supports Windows and Unix desktop. */
#ifdef __SWITCH__
int gdl_nx_random(void *out, size_t n); /* src/platform/switch/nx_init.c */
#endif

static int resume_random(uint8_t out[GDL_RESUME_BYTES])
{
#ifdef _WIN32
    typedef BOOLEAN (WINAPI *RandomFn)(PVOID, ULONG);
    HMODULE dll = LoadLibraryExW(L"advapi32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    RandomFn fn = dll ? (RandomFn)GetProcAddress(dll, "SystemFunction036") : NULL;
    int ok = fn && fn(out, GDL_RESUME_BYTES);
    if (dll)
        FreeLibrary(dll);
    return ok;
#elif defined(__SWITCH__)
    return gdl_nx_random(out, GDL_RESUME_BYTES);
#else
    int fd = open("/dev/urandom", O_RDONLY), at = 0;
    if (fd < 0)
        return 0;
    while (at < GDL_RESUME_BYTES) {
        ssize_t n = read(fd, out + at, (size_t)(GDL_RESUME_BYTES - at));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        at += (int)n;
    }
    close(fd);
    return at == GDL_RESUME_BYTES;
#endif
}

/* The random token is unique to this room and profile, and survives a
 * restart. Use the normal private profile folder, never the game's saves
 * or the log. A malformed file disables resume rather than guessing. */
static int resume_read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    int ok;
    if (!f)
        return 0;
    ok = fread(resume_local, 1, sizeof resume_local, f) == sizeof resume_local &&
         fgetc(f) == EOF && !ferror(f) && gdl_resume_present(resume_local);
    fclose(f);
    if (!ok)
        memset(resume_local, 0, sizeof resume_local);
    return ok;
}

static void resume_load_local(void)
{
    char path[1024], *pref = NULL;
    const char *dir = getenv("GDL_USER_DIR");
    int n;
    FILE *f;
#ifndef _WIN32
    int fd;
#endif
    memset(resume_local, 0, sizeof resume_local);
    resume_local_key = room_key;
    if (!room_key)
        return;
    if (!dir || !*dir)
        dir = pref = gdl_pref_path();
    if (!dir)
        return;
    n = snprintf(path, sizeof path, "%s/rejoin-%016llx.dat", dir, (unsigned long long)room_key);
    SDL_free(pref);
    if (n < 0 || (size_t)n >= sizeof path || resume_read_file(path))
        return;
    if (!resume_random(resume_local)) {
        memset(resume_local, 0, sizeof resume_local);
        return;
    }
#ifdef _WIN32
    f = fopen(path, "wbx");
#else
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    f = fd < 0 ? NULL : fdopen(fd, "wb");
    if (fd >= 0 && !f)
        close(fd);
#endif
    if (!f) {
        memset(resume_local, 0, sizeof resume_local);
        resume_read_file(path);
        return;
    }
    n = fwrite(resume_local, 1, sizeof resume_local, f) == sizeof resume_local;
    if (fclose(f) != 0 || !n)
        memset(resume_local, 0, sizeof resume_local);
}

static int resume_read_hello(Buf *in, uint8_t out[GDL_RESUME_BYTES])
{
    if (in->bad || in->left != GDL_RESUME_BYTES + 1 || g8(in) != RESUME_HELLO_TAG)
        return 0;
    memcpy(out, in->r, GDL_RESUME_BYTES);
    return gdl_resume_present(out);
}

static char room_code[8];
static int room_state;          /* 0 asking, 1 in, -1 refused */
static unsigned room_error;
static uint64_t last_keepalive_us;
static const char *online_room; /* gdl_net_set_online: NULL off, "" host, else the code */
static char online_room_buf[8];
/* The codes' letters (server/proto.go): no I, L, O, 0 or 1. */
#define ROOM_LETTERS "ABCDEFGHJKMNPQRSTUVWXYZ23456789"

void gdl_net_set_online(const char *room)
{
    if (!room) {
        online_room = NULL;
        return;
    }
    snprintf(online_room_buf, sizeof(online_room_buf), "%s", room);
    online_room = online_room_buf;
}

/* The control version this game speaks (server/proto.go). A server that
 * speaks only others answers ERROR S_ERR_VERSION in this version (type 5
 * and its reason mean the same in every version), then the oldest and
 * newest it speaks. */
#define S_VERSION 2 /* 2: host migration (S_PROMOTE); a version 1 server is spoken to in 1 */
#define S_PROMOTE 19
static unsigned srv_ver = S_VERSION; /* the version this server speaks with us */
static int server_forgot;            /* the server answered "not a member" (7) mid-session */
static int promote_want, promote_tries;
static uint64_t promote_us;
#define S_ERR_VERSION 11
#define S_ERR_LOCKED 12
/* Room settings and the public list (server/proto.go): TSettings from the
 * host (echoed), TList from anyone and its answer TRooms. */
#define S_SETTINGS 16
#define S_LIST 17
#define S_ROOMS 18
#define S_FLAG_PUBLIC 1
#define S_FLAG_LOCKED 2
#define S_FLAG_IN_GAME 4
#define S_FLAG_TAKES_NEW 8 /* a game of this build takes newcomers after its host changed too */
#define S_ENTRY 16 /* a TRooms entry: code, players, max, flags, difficulty, multiplayer, name (5) */
/* TList's want byte S_WANT_PING asks for TRoomsPing: each entry then the
 * host's round trip to the server (16 bits, ms, 0 unknown). A server from
 * before it answers TRooms. */
#define S_ROOMS_PING 20
#define S_ENTRY_PING (S_ENTRY + 2)
#define S_WANT_PING 1
static unsigned room_error_min; /* S_ERR_VERSION's oldest version */
enum { S_CREATE = 1, S_ROOM, S_JOIN, S_PEER, S_ERROR, S_KEEPALIVE, S_LEAVE, S_STATUS, S_JOINED, S_ADDRS,
       S_PUNCH_FAILED, S_REINTRO, S_INTRO, S_COOKIE };
/* The server's cookie for this console's address: a CREATE or JOIN without
 * it is answered with S_COOKIE only; asked again with it, the server knows
 * the request really came from here (docs/online.md). */
static uint64_t server_cookie;
static int keep_echo; /* the server echoed a keepalive (rejoin_restore) */
static uint64_t keep_echo_us; /* ... when, the last time */
static uint64_t keep_run_us;  /* ... and since when no answer was late (KEEP_RUN_US) */
#define KEEP_RUN_US 7000000u
/* This console's round trip to the server, which the host tells it in its
 * settings and keepalives for Find a game's estimates: the least of the
 * last SRV_RTT_N answers (a CREATE's, a keepalive's in the lobby), as an
 * answer can only come late, never early. */
#define SRV_RTT_N 4
static uint32_t srv_rtt_us[SRV_RTT_N];
static int srv_rtt_n, srv_rtt_at;
static uint64_t srv_ask_us;  /* the last CREATE or JOIN went out */
static uint64_t keep_sent_us; /* the last keepalive went out */

static void srv_rtt_sample(uint64_t us)
{
    if (us == 0 || us > 3000000u)
        return;
    srv_rtt_us[srv_rtt_at] = (uint32_t)us;
    srv_rtt_at = (srv_rtt_at + 1) % SRV_RTT_N;
    if (srv_rtt_n < SRV_RTT_N)
        srv_rtt_n++;
}

/* In ms for the server, 1 at least; 0 before any answer. */
static unsigned srv_rtt_ms(void)
{
    uint32_t best = UINT32_MAX;
    for (int i = 0; i < srv_rtt_n; i++)
        if (srv_rtt_us[i] < best)
            best = srv_rtt_us[i];
    if (!srv_rtt_n)
        return 0;
    best = (best + 500) / 1000;
    return best < 1 ? 1 : best > 5000 ? 5000 : best;
}
static int room_echo; /* the server echoed the room's settings (room_tick) */
static int cookie_new;

/* Punch-through: each link (the host's to each joiner, a joiner's to the
 * host) tries a direct path first. The server gives both sides the other's
 * addresses (as the server sees it, and as it sees itself on its own
 * network); both send T_PUNCH to both every 50 ms for up to 3 s, and the
 * first T_PUNCH_ACK that comes back picks the path. Without one the link
 * stays relayed (and the server hears T_PUNCH_FAILED). Each link picks its
 * own path; everything uses the one socket. */
typedef struct Link {
    int known;                   /* the other side's addresses came */
    struct sockaddr_in pub, loc; /* as the server saw it; as it saw itself */
    int path;                    /* GDL_NET_PATH_* */
    struct sockaddr_in direct;   /* where its answer came from */
    uint64_t punch_from, last_punch, last_ask;
    uint64_t intro_us;           /* the server's last INTRO for it (reconnect) */
    uint64_t reintro_us;         /* this side's last REINTRO while it was lost */
    uint64_t other_us;           /* the last answer to a punch from an address the server didn't give */
    uint64_t direct_us;          /* heard last over the direct path */
    uint64_t half_us;            /* punch_half's last punch */
} Link;
static Link links[PORTS];  /* by the other side's port: the host's 1-3, a joiner's 0 */
static int relay_only;     /* GDL_NET_RELAY_ONLY=1: never try a direct path (tests) */
static int drop_punch;     /* GDL_NET_DROP_PUNCH=1: ignore every punch (tests: the fallback) */
static int fake_addrs;     /* GDL_NET_FAKE_ADDRS=1: the server's addresses for the others replaced by
                            * ones that lead nowhere, so only a punch from elsewhere can make a path (tests) */
#define PUNCH_OTHER_US 1000000u /* answers to a punch from an address the server didn't give: one a second a link */
#define PUNCH_HALF_US 250000u   /* ... and punches to one that only hears (punch_half) */

/* The relay's packet rate (server/relay.go, Config.PacketsPerSec: 200 a
 * second from each member, past a burst of 400, dropped unanswered). In a
 * game the host used to send every joiner a T_MERGED on each new final
 * frame and every 8 ms besides, about 110 packets a second per joiner, and
 * each joiner 110 to the host: with three joiners relayed the host's 280+
 * a second lost thousands of packets, and the game waited. A link through
 * the server (online, any path but direct) now carries a game packet each
 * way when there is something new (a joiner's pad, new final frames: about
 * one a frame, 4 ms apart at the soonest), and else only a resend: from a
 * joiner 24 ms after its last, from the host 24 ms per relayed joiner
 * (24 to 68 ms) after its last to that joiner (host_send_paced,
 * join_send_paced). The start goes as before. Measured on a local relay at
 * the live limits, 20 ms each way: the host 53 a second with one joiner,
 * 84 with three; each joiner about 50; no drops, and rollbacks as before.
 * A T_MERGED repeats every frame not yet acknowledged, so a frame sent
 * later loses nothing. Direct and LAN links are as before. */
#define RELAY_GAP_US 24000u     /* a resend, per relayed joiner */
#define RELAY_GAP_MAX_US 68000u
#define RELAY_FRESH_US 4000u /* new pads or final frames: at once, but not in a burst */

static int link_relayed(int port)
{
    return online && port >= 0 && port < PORTS && links[port].path != GDL_NET_PATH_DIRECT;
}

/* The host: the gap between two packets to one relayed joiner. */
static uint64_t relay_gap_us(void)
{
    uint64_t gap = 0;

    for (int i = 0; i < PORTS; i++)
        if (i != (int)host_port && peers[i].used && !peers[i].dropped && link_relayed(i))
            gap += RELAY_GAP_US;
    return gap < RELAY_GAP_US ? RELAY_GAP_US : gap > RELAY_GAP_MAX_US ? RELAY_GAP_MAX_US : gap;
}

#define PUNCH_EVERY_US 50000u
#define PUNCH_FOR_US 3000000u
#define S_MIN_ASK 64 /* a CREATE or JOIN is padded to this (the server answers nothing larger) */

static void header(Buf *o, int type)
{
    netw_header(o, (unsigned)type, my_peer, key);
    if (online)
        o->lim = NETW_MAX - NETW_RELAY_PREFIX;
}

static void stand_in(struct sockaddr_in *a, unsigned peer)
{
    memset(a, 0, sizeof(*a));
    a->sin_family = AF_INET;
    a->sin_addr.s_addr = htonl(peer + 1);
}

static int is_stand_in(const struct sockaddr_in *a)
{
    uint32_t ip = ntohl(a->sin_addr.s_addr);
    return ip >= 1 && ip <= PORTS && a->sin_port == 0;
}

/* Sockets -------------------------------------------------------------------- */

#ifdef __SWITCH__
int gdl_nx_sockets(void); /* src/platform/switch/nx_init.c */
#endif

static int sock_up(void)
{
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        return -1;
#elif defined(__SWITCH__)
    if (gdl_nx_sockets() != 0)
        return -1;
#endif
    return 0;
}

static int parse_ip(const char *s, struct sockaddr_in *out, uint16_t port);

static int open_socket(uint16_t port)
{
    struct sockaddr_in a;
    int yes = 1, bound = 0;

    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == BAD_SOCK)
        return -1;
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, (const char *)&yes, sizeof(yes));
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    {
        /* GDL_NET_BIND=127.0.0.1: one machine only (tests). */
        struct sockaddr_in b;
        const char *bind_to = gdl_setting("GDL_NET_BIND");
        if (bind_to && *bind_to && parse_ip(bind_to, &b, 0) == 0) {
            a.sin_addr = b.sin_addr;
            bound = 1;
        }
    }
    a.sin_port = htons(port);
    /* A joiner leaves its port to its first send: it only takes replies,
     * which a PC's firewall lets through without asking the player, as
     * it does a game client's. The host listens on its port. */
    if ((port || bound) && bind(sock, (struct sockaddr *)&a, sizeof(a)) != 0) {
        close_sock(sock);
        sock = BAD_SOCK;
        return -1;
    }
#ifdef _WIN32
    {
        u_long nb = 1;
        DWORD got = 0;
        BOOL off = FALSE;
        ioctlsocket(sock, FIONBIO, &nb);
        /* A datagram to a port nothing listens on (a console that closed, a
         * punch) comes back as an ICMP error, which only Windows gives an
         * unconnected socket: the next recvfrom fails, and recv_one takes
         * that for an empty socket with the others' packets behind it. */
        WSAIoctl(sock, SIO_UDP_CONNRESET, &off, sizeof(off), NULL, 0, &got, NULL, NULL);
    }
#else
    fcntl(sock, F_SETFL, fcntl(sock, F_GETFL, 0) | O_NONBLOCK);
#endif
    return 0;
}

/* GDL_NET_CUT: whether a datagram to or from this address is cut now. */
static int cut_now(const struct sockaddr_in *a)
{
    if (!cut_until_us)
        return 0;
    if (now_us() >= cut_until_us) {
        cut_until_us = 0;
        say("GDL_NET_CUT: the network is back");
        return 0;
    }
    return !cut_direct || !online || a->sin_addr.s_addr != server_addr.sin_addr.s_addr ||
           a->sin_port != server_addr.sin_port;
}

/* Every datagram goes out here. */
static void net_send(const struct sockaddr_in *to, const void *data, size_t n)
{
    if (sock == BAD_SOCK || cut_now(to))
        return;
    sendto(sock, (const char *)data, (int)n, 0, (const struct sockaddr *)to, sizeof(*to));
}

static void send_raw(const struct sockaddr_in *to, const void *data, size_t n)
{
    if (online && is_stand_in(to) && links[ntohl(to->sin_addr.s_addr) - 1].path == GDL_NET_PATH_DIRECT) {
        net_send(&links[ntohl(to->sin_addr.s_addr) - 1].direct, data, n);
        return;
    }
    if (online && is_stand_in(to)) {
        /* Through the server: 'R', the room, where it goes, the packet. */
        unsigned char b[NETW_MAX + NETW_RELAY_PREFIX];
        if (room_state != 1 || n > NETW_MAX - NETW_RELAY_PREFIX)
            return;
        b[0] = 'R';
        b[1] = (unsigned char)room_handle;
        b[2] = (unsigned char)(room_handle >> 8);
        b[3] = (unsigned char)swap_place(ntohl(to->sin_addr.s_addr) - 1);
        memcpy(b + NETW_RELAY_PREFIX, data, n);
        net_send(&server_addr, b, n + NETW_RELAY_PREFIX);
        return;
    }
    net_send(to, data, n);
}

static void online_control(const unsigned char *p, size_t n);
static int punch_from_peer(const struct sockaddr_in *from);
static void punch_got(int k, const NetHeader *h, const struct sockaddr_in *from);
static int same_addr(const struct sockaddr_in *a, const struct sockaddr_in *b);
static int mesh_in(int k);
static void punch_half(int k, const NetHeader *h, const struct sockaddr_in *from);
static void old_host_straight(unsigned port, const struct sockaddr_in *from);
static void new_console_at(int k);

static void send_to(const struct sockaddr_in *to, const Buf *o)
{
    static int told;
    unsigned type = o->n > 5 ? o->b[5] : 0;

    /* Never more than NETW_MAX: a datagram cut by the path is lost. */
    if (o->full || o->n > NETW_MAX) {
        if (!told++)
            say("a packet (type %u) didn't fit in %u bytes; not sent", type, (unsigned)NETW_MAX);
        return;
    }
    if (type < 32 && o->n > biggest[type])
        biggest[type] = o->n;
    send_raw(to, o->b, o->n);
}

/* Online, to a joiner in the lobby: the game under way has a host that took
 * the place over (docs/online.md, "Host migration"). It plays on with its
 * own port, not 0 as in a lobby, and in a game the ports are the places as
 * they are: from its first packet on they are here too. 1 when h is that. */
static int host_plays_as(const NetHeader *h)
{
    unsigned k = host_place;

    if (mode != 2 || active || my_peer != NETW_NO_PEER || !k || h->peer != k || (h->key != room_key && h->key != 0))
        return 0;
    host_place = 0;
    host_port = k;
    links[k] = links[0];
    memset(&links[0], 0, sizeof(links[0]));
    stand_in(&host_addr, k);
    say("the game under way has player %u as its host", k + 1);
    return 1;
}

/* Waits up to `us` for a datagram. 1: one of this protocol's, its header
 * in *h, *in at what follows; -1: another protocol's (h->proto, h->type);
 * -2: not ours; 0: nothing came. */
/* The last time the socket was seen empty, and how long the last datagram
 * read may have waited in it (for the lobby's round trips). */
static uint64_t empty_us, hold_us;
/* The most datagrams a pass reads before the rest of its work (its sends,
 * the timeouts, the window): a flood of them can't hold it up. */
#define READ_MAX 1000

static int recv_one(Buf *in, NetHeader *h, struct sockaddr_in *from, uint64_t us)
{
    static unsigned char raw[2048];
    fd_set fds;
    struct timeval tv;
    socklen_t fl = sizeof(*from);
    int n, r;

    if (sock == BAD_SOCK) {
        /* No socket (a wake's new one didn't open yet): wait as asked. */
        SDL_Delay((Uint32)(us / 1000u));
        return 0;
    }
    if (us) {
        uint64_t t0 = now_us();
        FD_ZERO(&fds);
        FD_SET(sock, &fds);
        tv.tv_sec = (long)(us / 1000000u);
        tv.tv_usec = (long)(us % 1000000u);
        if (select((int)sock + 1, &fds, NULL, NULL, &tv) <= 0) {
            empty_us = now_us();
            return 0;
        }
        /* It came while select waited: it was read at once. */
        if (now_us() - t0 > 300u)
            empty_us = now_us();
    }
    n = (int)recvfrom(sock, (char *)raw, sizeof(raw), 0, (struct sockaddr *)from, &fl);
    if (n <= 0) {
        empty_us = now_us();
        return 0;
    }
    /* How long it may have waited in the socket while this console was
     * busy elsewhere (drawing the lobby, say): since the socket was last
     * seen empty. */
    hold_us = now_us() - empty_us;
    if (cut_now(from))
        return -2;
    if (online) {
        /* Only the server speaks to an online console: its own packets,
         * and the others' behind the relay prefix, from a stand-in. */
        if (from->sin_addr.s_addr != server_addr.sin_addr.s_addr || from->sin_port != server_addr.sin_port) {
            /* Straight from another console: only from an address the
             * server gave for it (or its answer came from), with the
             * room's key and its own port in the header. */
            int k = punch_from_peer(from);
            if (k < 0) {
                /* From an address the server didn't give: a punch with
                 * the room's key and the port of a link this console is
                 * making may still open a path (a console behind a VPN
                 * or with another adapter reports an address the others
                 * can't reach, and sends from the one they can). A peer
                 * is known by its port and key, not its address. */
                if (netw_parse(in, raw, (size_t)n, h) == 1 && room_key && h->key == room_key && h->peer < PORTS &&
                    links[h->peer].known && h->peer != room_peer) {
                    if (h->type == T_PUNCH || h->type == T_PUNCH_ACK)
                        punch_got((int)h->peer, h, from);
                    else if (mode == 1 && term && h->type == T_MERGED)
                        old_host_straight(h->peer, from);
                    else
                        punch_half((int)h->peer, h, from);
                }
                return -2;
            }
            if (netw_parse(in, raw, (size_t)n, h) != 1)
                return -2;
            if (k == 0 && host_plays_as(h))
                k = (int)host_port;
            /* A joiner's hello (before the welcome) has no key or port
             * yet; the session code checks them from there on. */
            if ((h->key != room_key && h->key != 0) || (h->peer != (unsigned)k && h->peer != NETW_NO_PEER))
                return -2;
            if ((h->type == T_PUNCH || h->type == T_PUNCH_ACK) && h->key == room_key && h->peer == (unsigned)k) {
                punch_got(k, h, from);
                return -2;
            }
            if (links[k].path == GDL_NET_PATH_DIRECT && same_addr(from, &links[k].direct))
                links[k].direct_us = now_us();
            stand_in(from, (unsigned)k);
            return 1;
        }
        if (n >= 6 && memcmp(raw, "GDLS", 4) == 0) {
            online_control(raw, (size_t)n);
            return -2;
        }
        if (n < NETW_RELAY_PREFIX || raw[0] != 'R' || room_state != 1 ||
            (unsigned)(raw[1] | raw[2] << 8) != room_handle || raw[3] >= PORTS)
            return -2;
        r = netw_parse(in, raw + NETW_RELAY_PREFIX, (size_t)n - NETW_RELAY_PREFIX, h);
        if (r == 1 && raw[3] == host_place)
            host_plays_as(h);
        /* As straight from another console: nobody speaks for another
         * player. The server says who sent it. */
        if (r == 1 && h->peer != swap_place(raw[3]) && h->peer != NETW_NO_PEER)
            return -2;
        stand_in(from, swap_place(raw[3]));
        return r == 1 ? 1 : r < 0 ? -1 : -2;
    }
    r = netw_parse(in, raw, (size_t)n, h);
    return r == 1 ? 1 : r < 0 ? -1 : -2;
}

static const char *addr_str(const struct sockaddr_in *a)
{
    static char s[4][32];
    static int k;
    unsigned ip = ntohl(a->sin_addr.s_addr);
    k = (k + 1) & 3;
    if (online && is_stand_in(a)) {
        snprintf(s[k], sizeof(s[k]), "the server (port %u)", ip - 1);
        return s[k];
    }
    snprintf(s[k], sizeof(s[k]), "%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255,
             (unsigned)ntohs(a->sin_port));
    return s[k];
}

static int same_addr(const struct sockaddr_in *a, const struct sockaddr_in *b)
{
    return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}

/* This machine's LAN address: the one a packet to the internet would
 * leave from (a UDP connect sends nothing). 0 if unknown. */
static uint32_t local_ip(void)
{
    struct sockaddr_in a, me;
    socklen_t l = sizeof(me);
    sock_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    uint32_t ip = 0;

    if (s == BAD_SOCK)
        return 0;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(0x08080808u);
    a.sin_port = htons(53);
    if (connect(s, (struct sockaddr *)&a, sizeof(a)) == 0 && getsockname(s, (struct sockaddr *)&me, &l) == 0)
        ip = ntohl(me.sin_addr.s_addr);
    close_sock(s);
    return ip;
}

static int parse_ip(const char *s, struct sockaddr_in *out, uint16_t port)
{
    unsigned a, b, c, d, p = port;
    char extra;
    int n = sscanf(s, "%u.%u.%u.%u:%u%c", &a, &b, &c, &d, &p, &extra);

    if ((n != 4 && n != 5) || a > 255 || b > 255 || c > 255 || d > 255 || (n == 5 && p == 0) || p > 65535)
        return -1;
    memset(out, 0, sizeof(*out));
    out->sin_family = AF_INET;
    out->sin_addr.s_addr = htonl(a << 24 | b << 16 | c << 8 | d);
    out->sin_port = htons((uint16_t)p);
    return 0;
}

/* Settings ---------------------------------------------------------------- */

static const char *setting(const char *env, const char *def)
{
    const char *v = gdl_setting(env);
    return v && *v ? v : def;
}

/* What the run before left for its room (rejoin_handoff): this process's
 * first lobby as a host only. The player may leave that lobby, which closes
 * the room, and host again from the menu: a new room, with nothing of the
 * old one's settings, places or removed players. */
static unsigned host_lobbies; /* so far, this one included */
static const char *room_setting(const char *env)
{
    return host_lobbies > 1 ? "" : setting(env, "");
}

/* Online: the server -------------------------------------------------------- */

#define SERVER_PORT 47475

/* [net] server: host:port, a name or an IPv4 address; the port defaults to
 * 47475. */
static int resolve_server(const char *s, struct sockaddr_in *out)
{
    char name[256];
    const char *colon = strrchr(s, ':');
    unsigned port = SERVER_PORT;
    struct addrinfo hints, *res = NULL;

    if (parse_ip(s, out, SERVER_PORT) == 0)
        return 0;
    snprintf(name, sizeof(name), "%.*s", colon ? (int)(colon - s) : (int)strlen(s), s);
    if (colon && (sscanf(colon + 1, "%u", &port) != 1 || port == 0 || port > 65535))
        return -1;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(name, NULL, &hints, &res) != 0 || !res)
        return -1;
    memcpy(out, res->ai_addr, sizeof(*out));
    out->sin_port = htons((uint16_t)port);
    freeaddrinfo(res);
    return 0;
}

/* The servers to try, in order (docs/online.md, "Servers"): [net] server's
 * (one, or several by commas); the build's own list (GDL_DEFAULT_SERVERS)
 * when it names the build's default; the one that last gave a room first.
 * srv_at is the one in server_addr. */
#define SRV_MAX 4
static char srv_list[SRV_MAX][256];
static int srv_n, srv_at;
static int server_heard; /* a control packet came from server_addr (room_ask) */

/* Where the last good server is kept: beside gdl.ini. */
static int servers_file(char *out, size_t n)
{
    const char *ini = gdl_config_path();
    const char *slash = ini ? strrchr(ini, '/') : NULL;
    const char *bslash = ini ? strrchr(ini, '\\') : NULL;
    if (bslash && (!slash || bslash > slash))
        slash = bslash;
    if (!slash)
        return -1;
    snprintf(out, n, "%.*s/online_server.txt", (int)(slash - ini), ini);
    return 0;
}

static void servers_add(const char *list)
{
    while (*list && srv_n < SRV_MAX) {
        size_t k = strcspn(list, ", ");
        if (k > 0 && k < sizeof(srv_list[0])) {
            snprintf(srv_list[srv_n], sizeof(srv_list[0]), "%.*s", (int)k, list);
            srv_n++;
        }
        list += k;
        list += strspn(list, ", ");
    }
}

static void servers_build(const char *setting_value)
{
    char path[1100], last[256] = "";
    FILE *f;

    srv_n = srv_at = 0;
    if (SDL_strcasecmp(setting_value, GDL_DEFAULT_SERVER) == 0)
        servers_add(GDL_DEFAULT_SERVERS);
    else
        servers_add(setting_value);
    if (srv_n > 1 && servers_file(path, sizeof(path)) == 0 && (f = fopen(path, "r")) != NULL) {
        if (fgets(last, sizeof(last), f))
            last[strcspn(last, "\r\n")] = 0;
        fclose(f);
        for (int i = 1; i < srv_n && last[0]; i++)
            if (SDL_strcasecmp(srv_list[i], last) == 0) {
                char t[256];
                memcpy(t, srv_list[i], sizeof(t));
                memmove(srv_list[1], srv_list[0], sizeof(srv_list[0]) * (size_t)i);
                memcpy(srv_list[0], t, sizeof(t));
                break;
            }
    }
}

/* The first server from i on whose name resolves; with use, it goes in
 * server_addr. -1 when none. */
static int servers_next(int i, int use)
{
    for (; i < srv_n; i++) {
        struct sockaddr_in a;
        if (resolve_server(srv_list[i], &a) != 0) {
            if (use)
                say("the server %s can't be found", srv_list[i]);
            continue;
        }
        if (use) {
            server_addr = a;
            srv_at = i;
        }
        return i;
    }
    return -1;
}

/* The server that gave a room goes first next time (only with a choice). */
static void servers_remember(void)
{
    char path[1100];
    FILE *f;

    if (srv_n < 2 || servers_file(path, sizeof(path)) != 0 || (f = fopen(path, "w")) == NULL)
        return;
    fprintf(f, "%s\n", srv_list[srv_at]);
    fclose(f);
}

static void server_send(unsigned type, const unsigned char *payload, size_t n, size_t pad_to)
{
    unsigned char b[NETW_MAX]; /* a JOIN with a 127-byte build and the cookie is 155; a LIST is padded to 651 */
    size_t len = 6 + n;
    if (len > sizeof(b))
        return;
    memcpy(b, "GDLS", 4);
    b[4] = (unsigned char)srv_ver;
    b[5] = (unsigned char)type;
    if (n)
        memcpy(b + 6, payload, n);
    if (pad_to > len && pad_to <= sizeof(b)) {
        memset(b + len, 0, pad_to - len);
        len = pad_to;
    }
    net_send(&server_addr, b, len);
}

static const char *server_error(unsigned why)
{
    switch (why) {
    case 1:
        return "that room is full";
    case 2:
        return "no room has that code";
    case 3:
        return "that room's host has another build (both need the same one)";
    case 4:
        return "the server says to slow down; try again in a minute";
    case 6:
        return "this network has as many rooms open as the server allows";
    case 7:
        return "the server no longer knows this console's room";
    case 8:
        return "the server is busy; try again in a few minutes";
    case 9:
        return "this network has as many players on the server as it allows";
    case 10:
        return "the host removed this console from that room";
    case S_ERR_LOCKED:
        return "the host closed that room to new players";
    case S_ERR_VERSION:
        return room_error_min > S_VERSION ? "the server speaks a newer version: this game is out of date"
                                          : "the server speaks an older version: the server is out of date";
    }
    return "the server refused";
}

static void read_addr(const unsigned char *b, struct sockaddr_in *a)
{
    memset(a, 0, sizeof(*a));
    a->sin_family = AF_INET;
    memcpy(&a->sin_addr.s_addr, b, 4); /* network order, as sent */
    a->sin_port = htons((uint16_t)(b[4] | b[5] << 8));
}

/* read_addr's 6 bytes. */
static void put_addr(Buf *o, const struct sockaddr_in *a)
{
    pbytes(o, &a->sin_addr.s_addr, 4);
    p16(o, ntohs(a->sin_port));
}

static int addr_ok(const struct sockaddr_in *a)
{
    return a->sin_addr.s_addr != 0 && a->sin_port != 0;
}

/* The other side of link k: its public and local addresses (12 bytes). */
static void got_addrs(int k, const unsigned char *b)
{
    Link *l = &links[k];
    if (l->known)
        return;
    read_addr(b, &l->pub);
    read_addr(b + 6, &l->loc);
    l->known = addr_ok(&l->pub) || addr_ok(&l->loc);
    l->punch_from = l->last_punch = 0;
    if (fake_addrs && l->known) {
        /* Test: addresses this console can't be reached from (an unused
         * loopback port), as a VPN's or a virtual adapter's would be. */
        memset(&l->pub, 0, sizeof(l->pub));
        l->pub.sin_family = AF_INET;
        l->pub.sin_addr.s_addr = htonl(0x7F000002u);
        l->pub.sin_port = htons(9);
        l->loc = l->pub;
    }
}

static const char *link_name(int k);

/* Reconnect: the server told this side link k's addresses again (it or
 * the other side asked, after the link went quiet). The punch starts
 * afresh; meanwhile, and if it fails again, the link's packets go through
 * the server. Both sides asking brings two INTROs; the second is ignored. */
static void got_intro(int k, const unsigned char *b)
{
    Link *l = &links[k];
    uint64_t t = now_us();
    struct sockaddr_in pub, loc;

    if (l->intro_us && t - l->intro_us < 1000000u)
        return;
    read_addr(b, &pub);
    read_addr(b + 6, &loc);
    if (!addr_ok(&pub) && !addr_ok(&loc))
        return;
    /* Another console with the room's key had the server move this place to
     * it (the one that had the place before, woken): the player heard here
     * straight all along stays where it is. */
    if (l->path == GDL_NET_PATH_DIRECT && t - l->direct_us < LOST_US / 2 && !same_addr(&pub, &l->pub))
        return;
    l->intro_us = t;
    l->pub = pub;
    l->loc = loc;
    l->known = 1;
    l->punch_from = l->last_punch = 0;
    say("%s: the server introduced us again (was %s); trying a direct path afresh, relayed meanwhile",
        link_name(k), l->path == GDL_NET_PATH_DIRECT ? "direct" : l->path == GDL_NET_PATH_RELAYED ? "relayed" :
                                                                                                   "trying");
    l->path = GDL_NET_PATH_TRYING;
}

/* A packet from the server itself. */
static void online_control(const unsigned char *p, size_t n)
{
    /* An ERROR reads the same in every version; anything else only in ours. */
    if (n < 6 || ((p[4] < 1 || p[4] > S_VERSION) && p[5] != S_ERROR))
        return;
    server_heard = 1;
    p += 6;
    n -= 6;
    switch (p[-1]) {
    case S_COOKIE: /* cookie, for the request again */
        if (n < 8 || room_state != 0)
            return;
        srv_rtt_sample(now_us() - srv_ask_us);
        server_cookie = 0;
        for (int i = 7; i >= 0; i--)
            server_cookie = server_cookie << 8 | p[i];
        cookie_new = 1;
        return;
    case S_ROOM: /* code, key, handle */
        if (n < 16 || room_state == 1 || mode != 1)
            return;
        memcpy(room_code, p, 6);
        room_code[6] = 0;
        room_key = 0;
        for (int i = 7; i >= 0; i--)
            room_key = room_key << 8 | p[6 + i];
        room_handle = (uint16_t)(p[14] | p[15] << 8);
        room_peer = 0;
        host_place = 0;
        room_state = 1;
        srv_rtt_sample(now_us() - srv_ask_us);
        return;
    case S_PEER: /* handle, peer, key, code */
        if (n < 11 || room_state == 1 || mode != 2)
            return;
        room_handle = (uint16_t)(p[0] | p[1] << 8);
        room_peer = p[2];
        room_key = 0;
        for (int i = 7; i >= 0; i--)
            room_key = room_key << 8 | p[3 + i];
        host_place = n >= 17 + 12 + 1 && p[29] < PORTS ? p[29] : 0;
        if (room_peer >= PORTS || room_peer == host_place)
            return;
        if (n >= 17 + 12)
            got_addrs(0, p + 17);
        room_state = 1;
        return;
    case S_JOINED: /* to the host: handle, peer, public, local */
        if (n < 15 || mode != 1 || room_state != 1 || (unsigned)(p[0] | p[1] << 8) != room_handle || p[2] >= PORTS ||
            swap_place(p[2]) == host_port)
            return;
        {
            /* A new member at a place with no one playing there (free, or
             * its player dropped): the link is the new console's, not the
             * one before it. Another console that asked for a dropped
             * player's seat and was refused leaves its path behind
             * otherwise, and the player reclaiming the seat at that place
             * next is never heard. */
            int k = (int)swap_place(p[2]);
            if (links[k].known && !(peers[k].used && !peers[k].dropped)) {
                memset(&links[k], 0, sizeof(links[k]));
                say("%s: a new console at its place; finding a path to it afresh", link_name(k));
            }
            if (!(peers[k].used && !peers[k].dropped))
                new_console_at(k);
            got_addrs(k, p + 3);
        }
        return;
    case S_INTRO: /* handle, the other side's place, public, local */
        if (n < 15 || room_state != 1 || (unsigned)(p[0] | p[1] << 8) != room_handle || p[2] >= PORTS)
            return;
        {
            unsigned k = swap_place(p[2]);
            if (mode == 1 ? k != host_port && peers[k].used && !peers[k].dropped : k == host_port)
                got_intro((int)k, p + 3);
        }
        return;
    case S_KEEPALIVE:
        keep_echo = 1;
        if (!keep_run_us || now_us() - keep_echo_us > KEEP_RUN_US)
            keep_run_us = now_us();
        keep_echo_us = now_us();
        /* In the lobby only: in a game the answer waits for the frame. */
        if (keep_sent_us && !room_in_game)
            srv_rtt_sample(now_us() - keep_sent_us);
        keep_sent_us = 0;
        return;
    case S_PROMOTE: /* echoed: the server moved the room's host here */
        if (n < 3 || !promote_want || mode != 1 || (unsigned)(p[0] | p[1] << 8) != room_handle || p[2] != room_peer)
            return;
        promote_want = 0;
        say("the server moved the room's host to this console (place %u)", room_peer);
        room_set = lobby.room;
        room_in_game = 1;
        room_resend();
        late_out_places();
        return;
    case S_SETTINGS:
        room_echo = 1;
        return;
    case S_ERROR:
        if (n < 1)
            return;
        /* An answer to a packet sent in a version since given up (the
         * requests in flight when a version 1 server first answered). */
        if (p[0] == S_ERR_VERSION && p[-2] != srv_ver)
            return;
        room_error = p[0];
        if (p[0] == S_ERR_VERSION && n >= 3 && p[2] >= 1 && p[2] < srv_ver) {
            /* A server from before version 2 (no host migration): ask
             * again in its version. */
            srv_ver = p[2];
            say("the server speaks control version %u: no host migration through it", srv_ver);
            if (room_state == 0)
                return;
        }
        if (p[0] == S_ERR_VERSION)
            room_error_min = n >= 2 ? p[1] : S_VERSION + 1;
        if (room_state != 1) {
            room_state = -1;
        } else if (p[0] == 7) {
            /* The server forgot this console (it restarted, or the room
             * expired); nothing more will come through it. */
            say("the server: %s", server_error(p[0]));
            room_state = -1;
            server_forgot = active;
        }
        return;
    }
}

/* Every 15 s (every 3 s while a link is lost): the room stays open, the
 * router's NAT keeps the port, and a moved port reaches the server. */
/* This console's local address (6 bytes, as in a CREATE or JOIN), once
 * known: keepalives carry it, so a host whose game started again (back in
 * its lobby, the room kept) tells the server where it is now. */
static unsigned char my_local[6];
static int my_local_ok;

static void online_keepalive(int lost)
{
    unsigned char b[19];
    uint64_t t = now_us();
    unsigned rtt = srv_rtt_ms();

    if (!online || room_state != 1 || t - last_keepalive_us < (lost ? 3000000u : 15000000u))
        return;
    last_keepalive_us = t;
    b[0] = (unsigned char)room_handle;
    b[1] = (unsigned char)(room_handle >> 8);
    b[2] = (unsigned char)room_peer;
    for (int i = 0; i < 8; i++)
        b[3 + i] = (unsigned char)(room_key >> (8 * i));
    memcpy(b + 11, my_local, 6);
    /* After the local address, the round trip (server/proto.go). */
    b[17] = (unsigned char)rtt;
    b[18] = (unsigned char)(rtt >> 8);
    server_send(S_KEEPALIVE, b, my_local_ok ? 19 : 11, 0);
    keep_sent_us = t;
}

static uint64_t last_bye_us; /* send_bye's last */

static int handed_over; /* this host handed its game to the others (session_leave) */

static void online_leave(void)
{
    unsigned char b[2];
    if (!online || room_state != 1 || sock == BAD_SOCK)
        return;
    /* A version 1 server closes the room when its host leaves, and with it
     * every relayed link of the players going on without this one: the
     * room is left to idle out instead. Version 2 keeps the room (PROMOTE
     * moves its host). */
    if (handed_over && srv_ver < 2) {
        say("leaving the room to the others: no LEAVE (a version 1 server would close it under them)");
        room_state = 0;
        return;
    }
    /* After a bye, a moment for it to pass through the room first: a
     * LEAVE that overtook it would close the room under it. */
    while (last_bye_us && now_us() - last_bye_us < 250000u)
        SDL_Delay(10);
    b[0] = (unsigned char)room_handle;
    b[1] = (unsigned char)(room_handle >> 8);
    for (int r = 0; r < 2; r++)
        server_send(S_LEAVE, b, sizeof(b), 0);
    room_state = 0;
}

static int lobby_events(void);

/* Which link a datagram from this address is (an address its server gave
 * or its answer came from); -1 for none. */
static int punch_from_peer(const struct sockaddr_in *from)
{
    for (int k = 0; k < PORTS; k++) {
        Link *l = &links[k];
        if (l->path == GDL_NET_PATH_DIRECT && same_addr(from, &l->direct))
            return k;
        if (l->known && ((addr_ok(&l->pub) && same_addr(from, &l->pub)) ||
                         (addr_ok(&l->loc) && same_addr(from, &l->loc))))
            return k;
    }
    return -1;
}

static void punch_send(int type, const struct sockaddr_in *to)
{
    Buf o;
    netw_header(&o, (unsigned)type, swap_place(room_peer), room_key);
    p8(&o, 0);
    net_send(to, o.b, o.n);
}

static const char *link_name(int k)
{
    static char s[32];
    if (k == 0)
        return "the host";
    snprintf(s, sizeof(s), "player %d", k + 1);
    return s;
}

/* A punch or its answer, straight from link k's other side. A punch gets
 * an answer (and, while this side has no path yet, a punch back, so its
 * answer comes); an answer is a path that works both ways. */
static void punch_got(int k, const NetHeader *h, const struct sockaddr_in *from)
{
    Link *l = &links[k];
    int other = !(l->path == GDL_NET_PATH_DIRECT && same_addr(from, &l->direct)) &&
                !(addr_ok(&l->pub) && same_addr(from, &l->pub)) && !(addr_ok(&l->loc) && same_addr(from, &l->loc));
    if (drop_punch || relay_only)
        return;
    if (h->type == T_PUNCH) {
        if (other) {
            /* An address the server didn't give: one answer a second for
             * the link, so it can't be used to reflect traffic. */
            uint64_t t = now_us();
            if (l->other_us && t - l->other_us < PUNCH_OTHER_US)
                return;
            l->other_us = t;
        }
        punch_send(T_PUNCH_ACK, from);
        if (l->path != GDL_NET_PATH_DIRECT)
            punch_send(T_PUNCH, from);
        return;
    }
    if (l->path == GDL_NET_PATH_DIRECT)
        return;
    l->direct = *from;
    l->direct_us = now_us();
    l->path = GDL_NET_PATH_DIRECT;
    say("%s: a direct path (to its %s address)", link_name(k),
        other ? "other" : addr_ok(&l->loc) && same_addr(from, &l->loc) ? "local" : "public");
}

/* The host, having taken the place over: merged pads straight from an address
 * of nobody's. The old host slept, and its place has another player by now.
 * Told it was replaced, once a second, before it asks the server for its
 * place again. */
static void old_host_straight(unsigned port, const struct sockaddr_in *from)
{
    static uint64_t last;
    Buf o;

    /* One that handed the game over says its last frames until it hears this
     * console, and plays on. */
    if (((mig.handed >> port) & 1) || now_us() - last < 1000000u)
        return;
    last = now_us();
    header(&o, T_BYE);
    p8(&o, NETW_BYE_DROPPED);
    net_send(from, o.b, o.n);
}

/* A joiner: the console at place k sends its game's packets straight here,
 * from an address this one doesn't know. Its punch was answered, but this
 * side's own, sent once with that answer, was lost (a player in a place
 * another one had, whose addresses only the host was given); or the path
 * here is still that of the player before. Punched again every 250 ms:
 * without the answer nothing it says straight is heard, its vote for a new
 * host neither. Only a player in the game, saying what joiners say to each
 * other (the old host, woken, sends merged pads), and never in place of a
 * path that is in use. */
static void punch_half(int k, const NetHeader *h, const struct sockaddr_in *from)
{
    Link *l = &links[k];
    uint64_t t = now_us();

    if (drop_punch || relay_only || mode != 2 || (l->half_us && t - l->half_us < PUNCH_HALF_US))
        return;
    if (k != (int)host_port && (!mesh_in(k) || (h->type != T_PEERPADS && h->type != T_MIGRATE)))
        return;
    if (l->path == GDL_NET_PATH_DIRECT) {
        if (t - l->direct_us < LOST_US)
            return;
        l->path = GDL_NET_PATH_RELAYED;
    }
    l->half_us = t;
    punch_send(T_PUNCH, from);
}

/* Online, link k is lost (nothing heard for LOST_US): this side goes on
 * sending to the last address, and asks the server to introduce both
 * sides again (S_REINTRO), at once and then every REINTRO_EVERY_US while
 * it stays lost. The server answers both with S_INTRO (got_intro). */
static void online_reintro(int k)
{
    Link *l = &links[k];
    unsigned char b[13];
    uint64_t t = now_us();

    if (!online || room_state != 1 || (l->reintro_us && t - l->reintro_us < REINTRO_EVERY_US))
        return;
    if (!l->reintro_us)
        say("%s: asking the server to introduce us again", link_name(k));
    l->reintro_us = t;
    b[0] = (unsigned char)room_handle;
    b[1] = (unsigned char)(room_handle >> 8);
    b[2] = (unsigned char)room_peer;
    b[3] = (unsigned char)swap_place((unsigned)k);
    for (int i = 0; i < 8; i++)
        b[4 + i] = (unsigned char)(room_key >> (8 * i));
    server_send(S_REINTRO, b, 12, 32);
}

/* The link is heard from again. */
static void link_back(int k)
{
    links[k].reintro_us = 0;
}

void gdl_net_wake(void)
{
    if (mode && sock != BAD_SOCK)
        wake_pending = 1;
}

/* After a wake (or GDL_NET_REBIND): the old socket went with the Wi-Fi.
 * A new one (the host on a LAN on its port again; otherwise any port,
 * which the others follow by the key), then online a keepalive at once,
 * so the server moves this console to its new port, and a fresh
 * introduction for every link. */
static void wake_check(void)
{
    static uint64_t last_try;
    uint64_t t;

    if (!wake_pending)
        return;
    t = now_us();
    if (last_try && t - last_try < 500000u)
        return;
    last_try = t;
    if (sock != BAD_SOCK) {
        say("woke from sleep: a new socket");
        close_sock(sock);
        sock = BAD_SOCK;
    }
    if (sock_up() != 0 || open_socket(mode == 1 && !online ? udp_port : 0) != 0) {
        say("no socket after the wake yet; trying again");
        return;
    }
    wake_pending = 0;
    last_try = 0;
    if (!online || room_state != 1)
        return;
    last_keepalive_us = 0;
    online_keepalive(1);
    for (int k = 0; k < PORTS; k++) {
        int in = mode == 1 ? (peers[k].used && !peers[k].dropped) : k == (int)host_port;
        if (in) {
            links[k].reintro_us = 0;
            online_reintro(k);
        }
    }
}

/* Every pass of the lobby and frame loops: punches while a link tries,
 * the fallback after PUNCH_FOR_US, and (the host) asking the server again
 * for addresses that didn't come. */
static void punch_tick(void)
{
    uint64_t t;

    wake_check();
    if (!online || room_state != 1)
        return;
    t = now_us();
    for (int k = 0; k < PORTS; k++) {
        Link *l = &links[k];
        /* A joiner: the host, and (the mesh) each other joiner the
         * roster gave addresses for. */
        int mate = mode == 2 && k != (int)host_port;
        int in = mode == 1 ? (k != (int)host_port && peers[k].used && !peers[k].dropped)
                           : !mate || (l->known && mesh_in(k));
        if (!in)
            continue;
        if (mode == 1)
            lobby.path[k] = l->path;
        else if (!mate)
            lobby.path[0] = lobby.path[swap_place(room_peer)] = l->path;
        if (!l->known) {
            if (mode == 1 && t - l->last_ask > 500000u) {
                unsigned char b[3] = {(unsigned char)room_handle, (unsigned char)(room_handle >> 8),
                                      (unsigned char)swap_place((unsigned)k)};
                server_send(S_ADDRS, b, sizeof(b), 32);
                l->last_ask = t;
            }
            continue;
        }
        if (l->path != GDL_NET_PATH_TRYING)
            continue;
        if (relay_only) {
            l->path = GDL_NET_PATH_RELAYED;
            say("%s: relayed through the server (GDL_NET_RELAY_ONLY)", link_name(k));
            continue;
        }
        if (!l->punch_from)
            l->punch_from = t;
        if (t - l->punch_from > PUNCH_FOR_US && mate) {
            /* Between joiners nothing goes through the server: no pads
             * straight to it, the host's merged pads carry them. */
            l->path = GDL_NET_PATH_RELAYED;
            say("%s: no direct path in %u s; its pads come with the host's", link_name(k),
                (unsigned)(PUNCH_FOR_US / 1000000u));
            continue;
        }
        if (t - l->punch_from > PUNCH_FOR_US) {
            unsigned char b[3] = {(unsigned char)room_handle, (unsigned char)(room_handle >> 8),
                                  (unsigned char)swap_place((unsigned)k)};
            l->path = GDL_NET_PATH_RELAYED;
            server_send(S_PUNCH_FAILED, b, sizeof(b), 0);
            say("%s: no direct path in %u s; relayed through the server", link_name(k),
                (unsigned)(PUNCH_FOR_US / 1000000u));
            continue;
        }
        if (t - l->last_punch >= PUNCH_EVERY_US) {
            l->last_punch = t;
            if (addr_ok(&l->pub))
                punch_send(T_PUNCH, &l->pub);
            if (addr_ok(&l->loc) && !same_addr(&l->loc, &l->pub))
                punch_send(T_PUNCH, &l->loc);
        }
    }
}

/* One server's answer (room_ask): no word from it within SERVER_TRY_US
 * while another is left to try; or, joining, no room by that code there. */
#define ROOM_NO_ANSWER (-3)
#define ROOM_UNKNOWN (-4)
#define SERVER_TRY_US 3000000u

/* The room, from the server at server_addr: the host makes one (CREATE), a
 * joiner finds the host's by its code (JOIN). Asked every half second until
 * the server answers, for up to 10 s. 0 when in, -1 when refused or no
 * answer, 1 when the player backed out; with more servers to try (more),
 * ROOM_NO_ANSWER after SERVER_TRY_US of silence and ROOM_UNKNOWN for an
 * unknown code. */
static int room_ask(int more)
{
    uint64_t start = now_us(), last = 0, wait = 500000u;
    int back = mode == 2 && atoi(setting("GDL_NET_BACK", "0")) != 0;
    unsigned char b[6 + 1 + 128 + 6 + 8];
    size_t n = 0, bl = strlen(GDL_NET_BUILD), cookie_at;

    if (bl > 127)
        bl = 127;
    if (mode == 2) {
        memcpy(b, room_code, 6);
        n = 6;
    }
    b[n++] = (unsigned char)bl;
    memcpy(b + n, GDL_NET_BUILD, bl);
    n += bl;
    room_state = 0;
    memset(links, 0, sizeof(links));
    {
        /* The local address, after the build: the socket gets its port
         * from its first send (a STATUS, answered and ignored), and the IP
         * the system would use toward the internet (or GDL_NET_BIND's). */
        struct sockaddr_in me;
        socklen_t ml = sizeof(me);
        uint32_t ip;
        server_send(S_STATUS, NULL, 0, 32);
        memset(&me, 0, sizeof(me));
        getsockname(sock, (struct sockaddr *)&me, &ml);
        ip = me.sin_addr.s_addr ? ntohl(me.sin_addr.s_addr) : local_ip();
        b[n++] = (unsigned char)(ip >> 24);
        b[n++] = (unsigned char)(ip >> 16);
        b[n++] = (unsigned char)(ip >> 8);
        b[n++] = (unsigned char)ip;
        b[n++] = (unsigned char)ntohs(me.sin_port);
        b[n++] = (unsigned char)(ntohs(me.sin_port) >> 8);
        memcpy(my_local, b + n - 6, 6);
        my_local_ok = 1;
    }
    /* The cookie, none at first: the server answers with one. */
    cookie_at = n;
    memset(b + n, 0, 8);
    n += 8;
    server_cookie = 0;
    cookie_new = 0;
    server_heard = 0;
    srv_rtt_n = srv_rtt_at = 0;
    keep_sent_us = 0;
    say(mode == 1 ? "asking the server %s (%s) for a room" : "asking the server %s (%s) for room %s",
        srv_list[srv_at], addr_str(&server_addr), room_code);
    while (room_state == 0) {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t = now_us();
        if (more && !server_heard && t - start > SERVER_TRY_US) {
            say("the server %s doesn't answer; trying the next", srv_list[srv_at]);
            return ROOM_NO_ANSWER;
        }
        if (t - start > 10000000u) {
            say("the server %s doesn't answer", srv_list[srv_at]);
            refuse(REFUSED_NO_ANSWER);
            return -1;
        }
        if ((int64_t)(t - last) > 500000 || cookie_new) {
            for (int i = 0; i < 8; i++)
                b[cookie_at + i] = (unsigned char)(server_cookie >> (8 * i));
            cookie_new = 0;
            server_send(mode == 1 ? S_CREATE : S_JOIN, b, n, S_MIN_ASK);
            last = srv_ask_us = t;
        }
        recv_one(&in, &h, &from, 20000);
        if (lobby_events() == GDL_NET_CANCEL) {
            room_state = -2;
            return 1;
        }
        /* Back from a regroup, sooner than the host's word that its
         * players left the room (rejoin_handoff): it only looks full.
         * Asked again after 0.5, 1, 2 and 4 s. */
        if (room_state < 0 && room_error == 1 && back && wait <= 4000000u) {
            say("the room still has its players from before; asking again in %.1f s", wait / 1e6);
            room_state = 0;
            start = now_us();
            last = start + wait - 500000u;
            wait *= 2;
        }
    }
    if (room_state < 0) {
        say("the server: %s", server_error(room_error));
        if (more && mode == 2 && room_error == 2)
            return ROOM_UNKNOWN; /* the host may be on another of the servers */
        if (room_error == 3)
            refuse(REFUSED_BUILD);
        else if (room_error == 1)
            refuse(REFUSED_FULL);
        else if (room_error == 2)
            refuse(REFUSED_NO_ROOM);
        else if (room_error == 4)
            refuse(REFUSED_SLOW_DOWN);
        else if (room_error == 6)
            refuse(REFUSED_ROOMS);
        else if (room_error == 8)
            refuse(REFUSED_BUSY);
        else if (room_error == 9)
            refuse(REFUSED_NETWORK);
        else if (room_error == 10)
            refuse(REFUSED_REMOVED);
        else if (room_error == S_ERR_LOCKED)
            refuse(REFUSED_LOCKED);
        else if (room_error == S_ERR_VERSION)
            refuse(room_error_min > S_VERSION ? REFUSED_OLD_GAME : REFUSED_OLD_SERVER);
        return -1;
    }
    last_keepalive_us = now_us();
    key = room_key;
    return 0;
}

/* The room, from the first of the servers that answers (servers_pick
 * resolved one into server_addr already): one silent for SERVER_TRY_US
 * gives way to the next, and a joiner whose code one doesn't know asks the
 * next too. The server that gave the room is remembered for next time. */
static int online_room_get(void)
{
    int r, unknown = 0;

    for (;;) {
        int more = srv_at + 1 < srv_n;
        r = room_ask(more);
        if (r != ROOM_NO_ANSWER && r != ROOM_UNKNOWN)
            break;
        unknown |= r == ROOM_UNKNOWN;
        if (servers_next(srv_at + 1, 1) < 0) {
            r = -1; /* none left: room_ask said why */
            refuse(REFUSED_NO_ANSWER);
            break;
        }
    }
    /* One server's "no such room" tells the player more than another's
     * silence. */
    if (r == -1 && unknown && refused == REFUSED_NO_ANSWER)
        refuse(REFUSED_NO_ROOM);
    if (r == 0)
        servers_remember();
    return r;
}

const char *gdl_net_room_code(void)
{
    return room_code;
}

const char *gdl_net_note(void)
{
    return lobby.note;
}

int gdl_net_configured(void)
{
    return gdl_config.net != 0;
}

int gdl_net_active(void)
{
    return active;
}

int gdl_net_local_port(void)
{
    return local_port;
}

/* The session's saves ------------------------------------------------------ */

/* The blob is the session's set (savestore.h): the options and the
 * characters as fixed-size records, never files. Every console checks
 * every field of it and plays from it in memory; each player has its own
 * eight slots, and only its console saves them, to its own disk. */
static unsigned char my_records[GDL_CHAR_SLOTS * GDL_CHAR_RECORD];
static int my_nrecords;

/* The host's set: each player's own characters in that player's own
 * slots (savestore.c gdl_store_assign), the host's options. */
static int make_blob(void)
{
    const unsigned char *recs[PORTS] = {0};
    int nrecs[PORTS] = {0};
    unsigned seats = 1;
    unsigned char prefs[GDL_PREFS_SIZE];
    int have_prefs;

    my_nrecords = gdl_store_mine(0, my_records);
    recs[0] = my_records;
    nrecs[0] = my_nrecords;
    for (int i = 1; i < PORTS; i++)
        if (peers[i].used) {
            seats |= 1u << i;
            recs[i] = up_got[i] + 5;
            nrecs[i] = peers[i].chars_done ? peers[i].nchars : 0;
        }
    have_prefs = gdl_store_own_prefs(prefs);
    /* One of its own: a set that came from a host is only as long as it was. */
    free(blob);
    if (!(blob = (unsigned char *)malloc(GDL_STORE_MAX)))
        return -1;
    blob_len = (uint32_t)gdl_store_assign(blob, have_prefs ? prefs : NULL, seats, recs, nrecs);
    blob_chunks = (blob_len + CHUNK - 1) / CHUNK;
    blob_hash = fnv(0xCBF29CE484222325ull, blob, blob_len);
    say("saves to send: %u characters%s, %u bytes", (unsigned)blob[6], have_prefs ? " and the options" : "",
        (unsigned)blob_len);
    /* The host plays from the same checked set as everyone. */
    if (gdl_store_load(blob, blob_len, 0) != 0) {
        say("the saves couldn't be put together");
        return -1;
    }
    return 0;
}

/* A joiner's own characters, read when the host lets it in, go up in
 * chunks until the host has them all. */
static unsigned char up_buf[UP_MAX];
static uint32_t up_len, up_chunks, up_acked;
static uint64_t up_last_us;

static void join_chars_begin(void)
{
    int n = gdl_store_mine((unsigned)local_port, up_buf + 5);
    memcpy(up_buf, "GDLU", 4);
    up_buf[4] = (unsigned char)n;
    up_len = 5u + (uint32_t)n * GDL_CHAR_RECORD;
    up_chunks = (up_len + CHUNK - 1) / CHUNK;
    up_acked = 0;
    up_last_us = 0;
    say("bringing %d of this console's characters", n);
}

static void join_chars_tick(void)
{
    uint64_t t = now_us();
    Buf o;

    if (up_acked >= up_chunks || t - up_last_us < 10000u)
        return;
    up_last_us = t;
    for (uint32_t c = up_acked; c < up_chunks && c < up_acked + 8; c++) {
        uint32_t off = c * CHUNK, len = up_len - off < CHUNK ? up_len - off : CHUNK;
        header(&o, T_CHARS);
        p32(&o, up_len);
        p16(&o, c);
        p16(&o, up_chunks);
        p16(&o, len);
        pbytes(&o, up_buf + off, len);
        send_to(&host_addr, &o);
    }
}

/* The host: joiner i's characters are all here. Each record is checked
 * again when the set is made; a whole that doesn't hold together brings
 * none. */
static void host_chars_done(int i)
{
    Peer *p = &peers[i];
    const unsigned char *u = up_got[i];
    unsigned n = p->up_len >= 5 ? u[4] : 0xFFu;

    p->chars_done = 1;
    p->nchars = 0;
    if (p->up_len < 5 || memcmp(u, "GDLU", 4) != 0 || n > GDL_CHAR_SLOTS ||
        p->up_len != 5u + n * GDL_CHAR_RECORD) {
        say("player %d's characters didn't check out; it plays without them", i + 1);
        return;
    }
    p->nchars = (int)n;
    say("player %d brings %u characters", i + 1, n);
}

/* Every joiner's characters are in (or it had 15 s to send them). */
static int chars_ready(void)
{
    uint64_t t = now_us();
    for (int i = 1; i < PORTS; i++) {
        Peer *p = &peers[i];
        if (!p->used || p->chars_done)
            continue;
        if (t - p->in_us < 15000000u)
            return 0;
        p->chars_done = 1;
        p->nchars = 0;
        say("player %d's characters didn't come; it plays without them", i + 1);
    }
    return 1;
}

static void say_characters(void)
{
    for (int seat = 0; seat < GDL_STORE_SEATS; seat++) {
        for (int s = 0; s < GDL_CHAR_SLOTS; s++) {
            unsigned char body[GDL_CHAR_SIZE];
            char xbox[64], name[9];
            int n;
            snprintf(xbox, sizeof(xbox), "U:\\0000000000%X\\Game.xsv", s + '0');
            n = gdl_store_file_of(seat, xbox, body, sizeof(body)); /* the signature, then the body */
            if (n < 20 + 8)
                continue;
            gdl_char_name(body + 20, name);
            say("player %d's slot %d: %s", seat + 1, s, name);
        }
    }
}

/* A joiner's set from the host: checked, then served from memory. */
static int unpack_blob(void)
{
    if (gdl_store_load(blob, blob_len, (unsigned)local_port) != 0)
        return -1;
    say("playing from the session's saves (in memory; this console saves only its own)");
    say_characters();
    return 0;
}

/* The frame loop ------------------------------------------------------------ */

/* The window's events, and with them the pads and keys. The lobby reads
 * them on every pass, so that a quick tap of a button is seen. */
static void read_events(void)
{
    if (!gdl_platform_poll()) {
        say("window closed");
        exit(0);
    }
}

/* The same at most 20 times a second, for a frame that waits. */
static void pump_events(void)
{
    static uint64_t last;
    uint64_t t = now_us();
    if (t - last < 50000u)
        return;
    last = t;
    read_events();
}

/* What a frame that waits says on screen, from STALL_US on, a few times a
 * second (src/game/net_screen.c draws it over the last frame). */
static void notice(uint64_t waited, const char *text, const char *line)
{
    static uint64_t last;
    uint64_t t = now_us();

    if (waited < STALL_US || !gdl_net_notice_hook || t - last < 100000u)
        return;
    last = t;
    gdl_net_notice_hook(text, line);
}

static const char *bye_reason(unsigned why)
{
    switch (why) {
    case NETW_BYE_LEFT:
        return "the player left";
    case NETW_BYE_HOST_ENDED:
        return "the host ended the game";
    case NETW_BYE_DESYNC:
        return "the games came apart";
    case NETW_BYE_DROPPED:
        return "the host dropped it";
    case NETW_BYE_CANCEL:
        return "left the lobby";
    case NETW_BYE_LOBBY:
        return "the host ended the game and went back to its lobby";
    case NETW_BYE_REMOVED:
        return "the host removed it";
    case NETW_BYE_HANDOVER:
        return "the host left the game to the others";
    case NETW_BYE_REGROUP:
        return "the games came apart; back to the host's lobby";
    }
    return "no reason given";
}

static const struct sockaddr_in *late_joining(void);

static void send_bye(unsigned why)
{
    Buf o;
    if (sock == BAD_SOCK)
        return;
    header(&o, T_BYE);
    p8(&o, why);
    last_bye_us = now_us();
    /* A few times, a little apart, so one lost packet doesn't leave the
     * others waiting for the timeout. */
    for (int r = 0; r < 3; r++) {
        if (r)
            SDL_Delay(4);
        if (mode == 1) {
            const struct sockaddr_in *joining = late_joining();
            for (int i = 0; i < PORTS; i++)
                if (peers[i].used && !peers[i].dropped)
                    send_to(&peers[i].addr, &o);
            if (joining)
                send_to(joining, &o);
        } else {
            send_to(&host_addr, &o);
        }
    }
}

static void mesh_say(void);

static void say_sizes(void)
{
    say("largest packets sent: pads %u bytes, merged pads %u, saves %u, pads to the other joiners %u (at most %u)",
        (unsigned)biggest[T_INPUT], (unsigned)biggest[T_MERGED], (unsigned)biggest[T_BLOB],
        (unsigned)biggest[T_PEERPADS], (unsigned)NETW_MAX);
    mesh_say();
}

/* At exit: the others hear this console leave instead of waiting for the
 * timeout. */
static void log_dump(void);

static void bye(void)
{
    log_dump();
    if (!active || sock == BAD_SOCK)
        return;
    stats_end();
    say_sizes();
    send_bye(mode == 1 ? NETW_BYE_HOST_ENDED : NETW_BYE_LEFT);
}

static Merged *slot(uint32_t f)
{
    return &merged[f & (RING - 1)];
}

/* The session's log (net_log.h, docs/netplay.md "Catching up") ---------------
 *
 * Every console logs each frame once it is final here, whoever merged it
 * (the host, or a new host after a migration), so any console can give a
 * late or desynced one the session's frames. GDL_NET_LOG_OUT=<file> writes
 * it when the session ends (tests, desync reports).
 *
 * GDL_NET_CATCHUP=<file> (tests): no network; this run plays a log's frames
 * as a session's, unpaced and undrawn in gameplay, as a console catching up
 * will. Its state hashes must match the console that wrote the log. */
/* Resyncing (docs/rollback.md, "Resyncing") ----------------------------------
 *
 * Only pads cross the network, so a desync used to end the session. Now
 * the host's game counts as right: a joiner whose state hash differs from
 * the host's is asked, in its T_MERGED, to resync from the last frame its
 * hash matched. rollback.c puts its game back to a checkpoint it kept from
 * no later than that frame and runs the frames since again on the final
 * pads (gdl_net_resync_want/_from, then gdl_net_resync_result), and the
 * joiner's T_INPUT says it did, with the last hash frame it had sent
 * before. The host compares its later hashes: the first that matches puts
 * it back in step; one that differs, a failed resync, or no match within
 * RESYNC_WAIT frames ends the session as before. GDL_NET_RESYNC=0 (tests)
 * ends it at the first desync. */
enum { RS_NONE, RS_ASKED, RS_DONE };
#define RESYNC_WAIT 600u   /* frames (20 s) a resync may take to show matching hashes */
#define RESYNC_AGAIN 900u  /* frames after a resync before another may be asked */
static int resync_on = 1;
int gdl_net_resync_want;       /* rollback.c: resync from a checkpoint no later than ... */
uint32_t gdl_net_resync_from;  /* ... this frame */
static unsigned rs_seen;       /* a joiner: the last ask's serial heard */
static unsigned rs_done;       /* ... and the one it answers */
static uint32_t rs_done_after; /* ... with its last hash frame sent before (UINT32_MAX: it couldn't) */
static unsigned resyncs_ok;
/* The host: it resynced itself once (every joiner's game differed from its
 * own, so its own is likely the one that's wrong), and that failed. */
static int host_rs_tried, host_rs_failed;
static uint32_t host_hash_last; /* the host: its newest hash frame */

/* The live copy (below, "The live copy"): where it stands on this console. */
uint32_t gdl_net_copy_at; /* rollback.c: the copy point's frame (0 none) */
static int copy_on = 1;   /* GDL_NET_COPY=0 (tests): none; a desync a resync didn't mend ends the session */
static int copy_fail_test; /* GDL_NET_COPY_FAIL=1 (tests): a copy to this console fails, so the session regroups */
static struct {
    unsigned serial;      /* the copy's (1-255), 0 none yet */
    uint32_t at;          /* its frame */
    unsigned targets;     /* the ports copied to */
    int open;             /* the host: decided, not ended yet */
    unsigned ended;       /* the host: the serial of the last copy ended (a late waiter hears it) */
    uint32_t done[3];     /* the host: the frames of the last copies (COPY_MAX) */
    unsigned seen;        /* a joiner: the last serial heard */
    int resumed;          /* a joiner: the host's end of `seen` heard */
} cp;
static int copy_wanted(int port, uint32_t frame);
static void copy_heard(unsigned serial, uint32_t at, unsigned targets);
static int copy_host_packet(int i, Buf *in, const NetHeader *h);
static int copy_join_packet(Buf *in, const NetHeader *h);
static void regroup(const char *why);
static void regroup_join(void);

/* rollback.c: the resync asked for is done (ok 0: no checkpoint to go back to). */
void gdl_net_resync_result(int ok)
{
    gdl_net_resync_want = 0;
    if (mode == 1) {
        host_rs_failed = !ok;
        say(ok ? "the host resynced its own game from a checkpoint; the next state hashes decide"
               : "the host can't resync its own game: no checkpoint from before the frames that differ");
        return;
    }
    rs_done = rs_seen;
    rs_done_after = ok ? pend_hash_frame : UINT32_MAX;
    say(ok ? "resynced: the game ran again from a checkpoint; the host checks the next state hashes"
           : "can't resync: no checkpoint from before the frames that differ (a load since?)");
}

static NetLog sess_log;
static int log_on;
static const char *log_off_why; /* why log_on went 0, for a desync's dump */
static int inputs_written;      /* desync dumps given the inputs this session (desync_inputs) */
static unsigned sess_start_delay; /* the delay the session began with (begin_session's final frames) */
int gdl_net_catching_up; /* netstate.c: gameplay frames skip their draw */
static struct {
    int on;
    unsigned char *b;
    size_t n, cap;
    NetLogReader r;
    uint32_t last; /* the log's last frame */
    int said;
    /* Joining mid-game: the log comes from the host as it plays (T_LOG). */
    int live, broken;
    uint32_t frame;      /* the frame played */
    uint32_t host_final; /* the host's last final frame, as last heard */
    int ack_due;
    uint64_t ack_us, began_us, note_us;
    int go;              /* T_LATEGO heard: */
    uint32_t j;          /* ... the frame this console's pads count from */
    unsigned go_delay;   /* ... and the delay then */
    int fast;            /* joined: unpaced until it has played up to the final frames */
    uint64_t wait_us;    /* time spent waiting for the log */
    int pace_was;
} cu;
static void join_end(int code, const char *title, const char *line);
static void join_send(void);
static void late_seats_in(void);

/* Joining again (below, "Joining again"): the host went while this console
 * was joining a game under way. */
#define JOIN_AGAIN 2             /* join_lobby's answer */
#define AGAIN_SILENT_US 5000000u /* the host silent this long: the others have a new one (MIG_SILENT_US, then the choosing) */
#define AGAIN_FOR_US 60000000u   /* the new host is looked for this long */
#define AGAIN_ANSWER_US 3000000u /* a hello not answered in this long: asked afresh */
#define AGAIN_MIG_US 5000000u    /* a player for less than AGAIN_NEW frames: no new host took it over in this long */
#define AGAIN_NEW 60u
#define AGAIN_MAX 3u             /* ... and this many times, one join after another */
static struct {
    unsigned n;        /* this join follows n stopped ones */
    int going;         /* the game was under way when this console came (T_WELCOME) */
    uint64_t until_us;
    unsigned waits;    /* the pauses so far */
    int member;        /* online, after starting again: its place in the room, to take over */
    uint16_t handle;
    uint64_t room_key;
    unsigned place;
    struct sockaddr_in at[PORTS]; /* a LAN: where the players in the game are, one of them the host now */
    int at_n;
} again;
static int again_can(int others);
static void again_restart(const char *why);
static int again_bye(unsigned why);

static void log_finals(void)
{
    while (log_on && sess_log.next <= final_through) {
        Merged *m = slot(sess_log.next);
        if (final_through - sess_log.next >= RING || m->frame != sess_log.next || !m->final) {
            say("the session's log lost frame %u; no late joins or resyncs from this console",
                (unsigned)sess_log.next);
            log_on = 0;
            log_off_why = "the log lost a frame";
            return;
        }
        if (!netlog_add(&sess_log, m->frame, m->mask, m->pad)) {
            say("the session's log is full at frame %u", (unsigned)sess_log.next);
            log_on = 0;
            log_off_why = "the log is full";
            return;
        }
    }
}

static void log_dump(void)
{
    const char *out = setting("GDL_NET_LOG_OUT", "");
    if (!out[0] || cu.on)
        return;
    log_finals();
    if (netlog_write_file(&sess_log, out))
        say("the session's log: frames %u-%u, %u bytes, in %s", (unsigned)sess_log.first,
            (unsigned)(sess_log.next ? sess_log.next - 1 : 0), (unsigned)sess_log.n, out);
    else
        say("GDL_NET_LOG_OUT: can't write %s", out);
}

/* Frames from the log into the merged ring up to `upto`, each final. A
 * log still coming (cu.live) may end within a frame: that frame waits for
 * the rest. */
static void catchup_fill(uint32_t upto)
{
    NetLogFrame fr;
    while (final_through < upto && !cu.broken) {
        Merged *m;
        NetLogReader keep = cu.r;
        if (!netlog_next(&cu.r, &fr)) {
            if (cu.live && cu.r.bad)
                cu.r = keep;
            return;
        }
        m = slot(fr.frame);
        /* The log starts with the session's first frames, which
         * begin_session made final already. */
        if (fr.frame <= final_through)
            continue;
        if (fr.frame != final_through + 1) {
            say("catching up: the log skips from frame %u to %u", (unsigned)final_through, (unsigned)fr.frame);
            cu.r.bad = 1;
            cu.broken = 1;
            return;
        }
        memset(m, 0, sizeof(*m));
        m->frame = fr.frame;
        m->final = 1;
        m->mask = fr.mask;
        memcpy(m->pad, fr.pad, sizeof(m->pad));
        final_through = fr.frame;
    }
}

/* Joining mid-game, the joiner: what it has of the log, the frame it
 * plays and its last final frame, to the host. */
static void cu_send_ack(void)
{
    Buf o;
    header(&o, T_LOGACK);
    p32(&o, (uint32_t)cu.n);
    p32(&o, cu.frame);
    p32(&o, final_through);
    send_to(&host_addr, &o);
    cu.ack_us = now_us();
    cu.ack_due = 0;
}

static void join_roster(Buf *in);

static void cu_packet(Buf *in, const NetHeader *h)
{
    if (h->key != key || h->peer != host_port)
        return;
    host_heard_us = now_us();
    if (h->type == T_LOG) {
        uint32_t off = g32(in), hf = g32(in);
        unsigned len = g16(in);
        if (in->bad || len > in->left)
            return;
        cu.host_final = hf;
        cu.ack_due = 1;
        if (off != cu.n || !len)
            return;
        if (cu.n + len > cu.cap) {
            size_t cap = cu.cap ? cu.cap * 2 : 64u << 10;
            unsigned char *b;
            while (cap < cu.n + len)
                cap *= 2;
            if (cap > NETLOG_MAX_BYTES || !(b = (unsigned char *)realloc(cu.b, cap))) {
                cu.broken = 1;
                return;
            }
            cu.b = b;
            cu.cap = cap;
        }
        memcpy(cu.b + cu.n, in->r, len);
        cu.n += len;
        cu.r.b = cu.b;
        cu.r.n = cu.n;
    } else if (h->type == T_LATEGO) {
        uint32_t j = g32(in);
        unsigned d = g8(in);
        if (!in->bad && d >= 1 && d <= 10 && !cu.go) {
            cu.go = 1;
            cu.j = j;
            cu.go_delay = d;
        }
    } else if (h->type == T_ROSTER) {
        join_roster(in);
    } else if (h->type == T_BYE) {
        unsigned why = g8(in);
        say("the host stopped this console's join: %s", bye_reason(why));
        if (why == NETW_BYE_REGROUP)
            regroup_join();
        if (again_bye(why) && again_can(1))
            again_restart(bye_reason(why));
        if (again_bye(why))
            join_end(0, "The host ended the game", "The session is over on every console.");
        join_end(3, "Couldn't join the game", "The host stopped this console's join.");
    }
}

/* The network while catching up: the log in, the answers out (at once
 * for new bytes, else every 100 ms), the host's silence timed. */
static void cu_pump(uint64_t wait)
{
    Buf in;
    NetHeader h;
    struct sockaddr_in from;
    int r;
    uint64_t t;

    for (int k = 0; k < READ_MAX && (r = recv_one(&in, &h, &from, 0)) != 0; k++)
        if (r == 1)
            cu_packet(&in, &h);
    if (wait && recv_one(&in, &h, &from, wait) == 1)
        cu_packet(&in, &h);
    online_keepalive(0);
    punch_tick();
    t = now_us();
    if ((cu.ack_due && t - cu.ack_us > 4000u) || t - cu.ack_us > 100000u)
        cu_send_ack();
    if (t - host_heard_us > AGAIN_SILENT_US && again_can(t - host_heard_us > timeout_us ? 1 : 2))
        again_restart("is silent");
    if (t - host_heard_us > timeout_us)
        join_end(3, "Connection lost", "Nothing came from the host while this console joined.");
}

/* Joining mid-game: the session from its start, played from the log as it
 * comes; begin_session came first. */
static void cu_live_begin(void)
{
    free(cu.b);
    memset(&cu, 0, sizeof(cu));
    netlog_reader(&cu.r, NULL, 0, 0);
    cu.on = 1;
    cu.live = 1;
    cu.began_us = now_us();
    cu.pace_was = pace;
    pace = 0;
    gdl_net_catching_up = 1;
    host_heard_us = now_us();
    cu_send_ack();
}

/* The host's T_LATEGO heard: from frame n on this console plays as any
 * joiner, its pads counting from cu.j, unpaced until it has played up to
 * the final frames. */
static void cu_switch(uint32_t n)
{
    cu.on = 0;
    gdl_net_catching_up = 0;
    delay = cu.go_delay;
    host_acked = cu.j - 1;
    final_us = now_us(); /* the frames so far came from the log */
    input_through = n + delay - 1; /* below cu.j: the host chose it past every frame played here */
    cu.fast = 1;
    say("joining the game: this console's pads count from frame %u (it is at frame %u, final %u, in %.1f s, "
        "%.1f s of it waiting for the log's %u bytes)",
        (unsigned)cu.j, (unsigned)n, (unsigned)final_through, (now_us() - cu.began_us) / 1e6, cu.wait_us / 1e6,
        (unsigned)cu.n);
    free(cu.b);
    cu.b = NULL;
    cu.n = cu.cap = 0;
    join_send();
}

static void catchup_frame(uint32_t n)
{
    static uint64_t lap_us;
    cu.frame = n;
    if (n % 1000 == 0) {
        /* How fast it goes, for the log (and the Switch's catch-up time). */
        uint64_t t = now_us();
        if (lap_us && n)
            say("catching up: frame %u, the last 1000 in %.2f s", (unsigned)n, (t - lap_us) / 1e6);
        lap_us = t;
    }
    catchup_fill(n + 8);
    if (cu.live) {
        uint64_t t0 = now_us(), told = 0;
        while (final_through < n && !cu.go) {
            uint64_t t = now_us();
            if (cu.broken)
                join_end(3, "Couldn't join the game", "The game's frames came through damaged.");
            cu_pump(2000);
            catchup_fill(n + 8);
            if (t - t0 > 100000u)
                pump_events();
            if (t - t0 > 2000000u && t - told > 2000000u) {
                say("catching up: frame %u waits for the host's log", (unsigned)n);
                told = t;
            }
        }
        cu.wait_us += now_us() - t0;
        cu_pump(0);
        log_finals();
        late_seats_in();
        if (gdl_net_notice_hook && now_us() - cu.note_us > 250000u) {
            char line[96];
            uint32_t of = cu.host_final > n ? cu.host_final : n;
            cu.note_us = now_us();
            snprintf(line, sizeof(line), "Catching up with the game: %u%%", (unsigned)((uint64_t)n * 100u / (of ? of : 1)));
            gdl_net_notice_hook("Joining the game", line);
        }
        return;
    }
    if (!cu.said && n >= cu.last) {
        cu.said = 1;
        gdl_net_catching_up = 0;
        say("caught up: frame %u, the log's last%s", (unsigned)n, cu.r.bad ? " (it had bad bytes)" : "");
    }
}

/* The mesh (docs/netplay.md, "The mesh") --------------------------------------
 *
 * Each joiner also sends its own pads straight to every other joiner
 * (T_PEERPADS): on a LAN to the address the host's roster gives for it,
 * online through the server, which forwards any place to any place. A pad
 * heard this way stands in for that player's prediction
 * (gdl_net_final_pad) until the host's merged pads make the frame final.
 * Only those count, so the host still decides every drop and the desync
 * rules stay as they are; a hint that turns out wrong (the player dropped
 * from that frame) costs one ordinary rollback. The same packet without
 * pads goes every quarter second in the lobby, for the round trip the
 * lobby's Details show. GDL_NET_MESH=0 turns it off (tests). */
typedef struct Mate {
    int known;                /* a LAN: an address to send to (the roster's, or where it sends from) */
    struct sockaddr_in addr;
    GdlNetPad in[RING];       /* its pads heard, by frame */
    uint32_t in_frame[RING];  /* ... the frame + 1 of each, 0 none */
    uint32_t have_through;    /* its pads heard (or final here) for every frame up to here: the ack */
    uint32_t newest;          /* the newest frame heard */
    uint32_t acked;           /* this console's pads it has, up to here */
    unsigned stamp;           /* its clock as last heard (ms, 16 bits) */
    uint64_t stamp_us;        /* ... when */
    int stamp_ok;
    int rtt_ms;               /* round trip, smoothed; -1 not known */
    uint32_t packets;         /* T_PEERPADS heard */
    uint32_t early, same;     /* frames whose pad came before the merged pads; of them, the same pad */
} Mate;
static Mate mates[PORTS];
static int mesh_on = 1;
extern int gdl_net_rollback_window; /* below */
static uint64_t mesh_lobby_us;
#define MESH_LOBBY_EVERY_US 250000u

static unsigned ms16(void)
{
    return (unsigned)(now_us() / 1000u) & 0xFFFFu;
}

/* Whether joiner k is in now: in the lobby one in the roster, in the
 * session one the last final frame has (the host drops players). */
static int mesh_in(int k)
{
    unsigned in;

    if (!mesh_on || mode != 2 || k < 0 || k >= PORTS || k == local_port || k == (int)host_port)
        return 0;
    in = active ? slot(final_through)->mask : lobby.in_mask;
    return (in >> k) & 1;
}

/* Whether this joiner sends to and hears from joiner k now: one in, with an
 * address (a LAN) or a punched direct path (online: never through the
 * server), and in a session only with rollback, which the pads are for. */
static int mesh_with(int k)
{
    if (!mesh_in(k) || (active && gdl_net_rollback_window <= 0))
        return 0;
    return online ? links[k].known && links[k].path == GDL_NET_PATH_DIRECT : mates[k].known;
}

/* The round trip to joiner k for the lobby (ms): -1 not known, -2 online
 * with no direct path (the host's merged pads carry its pads then). */
static int mesh_ms_here(int k)
{
    if (!mesh_in(k))
        return -1;
    if (online && links[k].known && links[k].path == GDL_NET_PATH_RELAYED)
        return -2;
    return mesh_with(k) ? mates[k].rtt_ms : -1;
}

/* On the wire (T_READY, T_ROSTER): 0xFFFF not known, 0xFFFE no direct path. */
static unsigned mesh_ms_wire(int ms)
{
    return ms == -2 ? 0xFFFEu : ms < 0 ? 0xFFFFu : ms > 0xFFFD ? 0xFFFDu : (unsigned)ms;
}

static int mesh_ms_read(unsigned v)
{
    return v == 0xFFFFu ? -1 : v == 0xFFFEu ? -2 : (int)v;
}

static void mesh_send(int k)
{
    Mate *m = &mates[k];
    struct sockaddr_in to;
    Buf o;
    size_t at;
    unsigned count = 0;
    uint32_t first = m->acked + 1;
    uint64_t held = m->stamp_ok ? (now_us() - m->stamp_us) / 1000u : 0xFFFFu;

    if (!mesh_with(k))
        return;
    if (online)
        stand_in(&to, (unsigned)k);
    else
        to = m->addr;
    header(&o, T_PEERPADS);
    p32(&o, m->have_through);
    p16(&o, ms16());
    p16(&o, m->stamp_ok ? m->stamp : 0);
    p16(&o, held > 0xFFFEu ? 0xFFFFu : (unsigned)held);
    if (!active)
        first = 0;
    else if (first <= input_through && input_through - first >= RING / 2)
        first = input_through - WINDOW + 1;
    p32(&o, first);
    at = o.n;
    p8(&o, 0);
    for (uint32_t f = first; active && f <= input_through && count < WINDOW && netw_room(&o) >= NETW_PAD_BYTES; f++) {
        ppad(&o, &mine[f & (RING - 1)]);
        count++;
    }
    o.b[at] = (unsigned char)count;
    send_to(&to, &o);
}

/* Each frame (join_frame), with this console's pads: to every other joiner. */
static void mesh_send_all(void)
{
    for (int k = 0; k < PORTS; k++)
        mesh_send(k);
}

/* The lobby's own row of round trips, as measured here. */
static void mesh_lobby_row(void)
{
    if (mode != 2 || local_port < 1)
        return;
    for (int k = 0; k < PORTS; k++)
        lobby.mesh_ping[local_port][k] = mesh_ms_here(k);
}

/* In the joiner's lobby, every pass once welcomed. */
static void mesh_lobby_tick(void)
{
    uint64_t t = now_us();

    mesh_lobby_row();
    if (t - mesh_lobby_us < MESH_LOBBY_EVERY_US)
        return;
    mesh_lobby_us = t;
    mesh_send_all();
}

/* The pads heard from joiner k for every frame up to here, or final. */
static void mesh_advance(Mate *m)
{
    if (m->have_through < final_through)
        m->have_through = final_through;
    while (m->in_frame[(m->have_through + 1) & (RING - 1)] == m->have_through + 2)
        m->have_through++;
}

/* A T_PEERPADS from another joiner (the lobby's, or the session's). */
static void mesh_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from)
{
    int k = (int)h->peer;
    Mate *m;
    uint32_t ack, first;
    unsigned stamp, echo, held, count;

    if (!mesh_on || mode != 2 || !key || h->key != key || k < 0 || k >= PORTS || k == local_port ||
        k == (int)host_port)
        return;
    m = &mates[k];
    mig.heard_us[k] = now_us();
    /* A LAN: where it sends from is where it is (a joiner behind a proxy
     * reaches this one through the host's address: the roster's stays). */
    if (!online && !same_addr(from, &host_addr) && !same_addr(from, &first_host_addr) &&
        (!m->known || !same_addr(from, &m->addr))) {
        if (m->known)
            say("player %d now sends its pads from %s (was %s)", k + 1, addr_str(from), addr_str(&m->addr));
        m->addr = *from;
        m->known = 1;
    }
    ack = g32(in);
    stamp = g16(in);
    echo = g16(in);
    held = g16(in);
    first = g32(in);
    count = g8(in);
    if (in->bad)
        return;
    if (!m->packets++)
        say("player %d: its pads come straight to this console too", k + 1);
    m->stamp = stamp;
    m->stamp_us = now_us();
    m->stamp_ok = 1;
    if (held != 0xFFFFu) {
        unsigned rtt = (ms16() - echo - held) & 0xFFFFu;
        if (rtt < 10000u)
            m->rtt_ms = m->rtt_ms < 0 ? (int)rtt : (m->rtt_ms * 7 + (int)rtt + 4) / 8;
    }
    if (!active)
        return;
    if (ack > m->acked && ack <= input_through)
        m->acked = ack;
    for (unsigned c = 0; c < count; c++) {
        GdlNetPad pad;
        uint32_t f = first + c;
        gpad(in, &pad);
        if (in->bad)
            return;
        if (f <= final_through || f - final_through >= RING / 2)
            continue;
        m->in[f & (RING - 1)] = pad;
        m->in_frame[f & (RING - 1)] = f + 1;
        if (f > m->newest)
            m->newest = f;
    }
    mesh_advance(m);
}

/* Frame f became final here (join_packet): how the hints did. */
static void mesh_final(uint32_t f, const Merged *mg)
{
    for (int k = 1; k < PORTS; k++) {
        Mate *m = &mates[k];
        if (!mesh_with(k))
            continue;
        if (m->in_frame[f & (RING - 1)] == f + 1 && (mg->mask >> k) & 1) {
            m->early++;
            if (memcmp(&m->in[f & (RING - 1)], &mg->pad[k], sizeof(GdlNetPad)) == 0)
                m->same++;
        }
        mesh_advance(m);
    }
}

/* A frame not final yet: the newest pad joiner `port` sent this console for
 * it or a frame before it (1), or -1 for none (then the prediction is the
 * last final frame's, as without the mesh). */
static int mesh_hint(uint32_t f, int port, GdlNetPad *st)
{
    Mate *m;
    uint32_t g;

    if (port < 0 || port >= PORTS || !active || !mesh_with(port))
        return -1;
    m = &mates[port];
    if (m->newest <= final_through)
        return -1;
    for (g = f < m->newest ? f : m->newest; g > final_through; g--)
        if (m->in_frame[g & (RING - 1)] == g + 1) {
            *st = m->in[g & (RING - 1)];
            st->buttons &= (uint16_t)~GDL_NET_MOVIE_BITS;
            return 1;
        }
    return -1;
}

/* The session starts (begin_session): the lobby's addresses and round trips
 * stay. */
static void mesh_begin(void)
{
    for (int k = 0; k < PORTS; k++) {
        Mate *m = &mates[k];
        memset(m->in_frame, 0, sizeof(m->in_frame));
        m->have_through = m->acked = delay;
        m->newest = 0;
        m->early = m->same = 0;
    }
}

/* How player k + 1's own pads came, when this console heard any. */
static void mesh_say_one(int k)
{
    const Mate *m = &mates[k];

    if (m->packets)
        say("mesh: player %d: %u packets heard, round trip %d ms; its pads came before the merged pads for %u "
            "frames (%u the same)",
            k + 1, (unsigned)m->packets, m->rtt_ms, (unsigned)m->early, (unsigned)m->same);
}

/* At the session's end, with the packet sizes. A player who left before it
 * was said then (late_seat_out). */
static void mesh_say(void)
{
    for (int k = 0; k < PORTS; k++)
        mesh_say_one(k);
}

/* Rollback (src/game/rollback.c, docs/rollback.md). gdl_net_run_ahead:
 * frames a console may run past the last frame whose pads every console
 * has, on predicted pads (0: lockstep). gdl_net_replaying: the frame is a
 * replay, which sends, waits for and paces nothing. gdl_net_hash_at: the
 * state hash a frame ended with, once its pads are final. */
int gdl_net_run_ahead;
int gdl_net_replaying;
/* The host's rollback window, set before the lobby: the delay it picks
 * leaves the window to cover the rest of the round trip. */
int gdl_net_rollback_window;
/* Rollback as this console's settings ask for it (its window; 0 off). The
 * session runs it only when every console asks: the host decides at the
 * start (lobby.rollback) and says so in T_START; gdl_net_rollback_window is
 * then the session's (0 in lockstep). */
static int rollback_want;

/* The host's lobby: rollback in the session if it starts now (1), asked
 * for here but a joiner has it off (2: lockstep), or not asked for (0). */
static int host_rollback_state(int *off_port)
{
    if (!rollback_want)
        return 0;
    for (int i = 1; i < PORTS; i++)
        if (peers[i].used && !peers[i].rollback) {
            if (off_port)
                *off_port = i;
            return 2;
        }
    return 1;
}
#define ROLLBACK_DELAY_MIN 2u
uint64_t (*gdl_net_hash_at)(uint32_t frame);

uint32_t gdl_net_final_through(void)
{
    return final_through;
}

/* A final frame's pad for a port: 1 with the pad, 0 when the port has no
 * player that frame, -1 when the frame isn't final (or is too old). A frame
 * not final yet may have another joiner's own pad, sent here straight (the
 * mesh, mesh_hint): 1 with that, which stands in for the prediction until
 * the merged pads come (only frames up to gdl_net_final_through are final;
 * rollback checks those). */
int gdl_net_final_pad(uint32_t f, int port, GdlNetPad *st)
{
    Merged *m = slot(f);
    memset(st, 0, sizeof(*st));
    if (f > final_through && f - final_through < RING / 2)
        return mesh_hint(f, port, st);
    if (port < 0 || port >= PORTS || f > final_through || m->frame != f || !m->final)
        return -1;
    if (!(m->mask & (1u << port)))
        return 0;
    *st = m->pad[port];
    st->buttons &= (uint16_t)~GDL_NET_MOVIE_BITS;
    return 1;
}

/* This console's own pad for a frame, known once read (delay frames
 * ahead of need): 1 with it, -1 when it isn't read yet or is too old. */
int gdl_net_own_pad(uint32_t f, GdlNetPad *st)
{
    uint32_t through = mode == 1 ? own_through : input_through;
    memset(st, 0, sizeof(*st));
    if (f > through || through - f >= RING / 2)
        return -1;
    *st = (mode == 1 ? own : mine)[f & (RING - 1)];
    st->buttons &= (uint16_t)~GDL_NET_MOVIE_BITS;
    return 1;
}

static void tell_desync(uint32_t frame, int port, uint64_t mine_h, uint64_t theirs)
{
    if (mode == 1 && copy_wanted(port, frame))
        return; /* the host puts its game into that console (or every console regroups) */
    if (desync_frame == UINT32_MAX || frame < desync_frame)
        desync_frame = frame;
    say("DESYNC at frame %u: player %d's game differs (host %016llX, player %d %016llX)", (unsigned)frame,
        port + 1, (unsigned long long)mine_h, port + 1, (unsigned long long)theirs);
}

static unsigned bits4(unsigned m)
{
    return (m & 1) + ((m >> 1) & 1) + ((m >> 2) & 1) + ((m >> 3) & 1);
}

static void local_pad(GdlNetPad *p);

/* Host ------------------------------------------------------------------------ */

static void host_send(Peer *p, int port)
{
    Buf o;
    uint32_t first = p->acked + 1;
    size_t at;
    unsigned count = 0;
    int lead = p->lead < -128 ? -128 : p->lead > 127 ? 127 : p->lead;

    if (!p->used || p->dropped)
        return;
    (void)port;
    header(&o, T_MERGED);
    p32(&o, p->have_through);
    p32(&o, desync_frame);
    p8(&o, (unsigned)(lead & 0xFF));
    {
        /* The last raise, by its frame from `first` (a raise long past
         * says none). */
        int64_t rel = (int64_t)raise_frame - (int64_t)first;
        int close_by = raise_to && rel > -30000 && rel < 30000;
        /* The term (takeovers so far) rides in the byte's top half. */
        p8(&o, (close_by ? raise_to : 0) | (term & 15u) << 4);
        p16(&o, close_by ? (unsigned)(uint16_t)(int16_t)rel : 0);
    }
    p32(&o, first);
    at = o.n;
    p8(&o, 0);
    /* As many unacknowledged frames as WINDOW and the bytes allow. */
    for (uint32_t f = first; f <= final_through && count < WINDOW; f++) {
        Merged *m = slot(f);
        if (netw_room(&o) < NETW_MERGED_FRAME(bits4(m->mask)) + 5)
            break;
        p8(&o, m->mask);
        for (int i = 0; i < PORTS; i++)
            if (m->mask & (1u << i))
                ppad(&o, &m->pad[i]);
        count++;
    }
    o.b[at] = (unsigned char)count;
    /* Resyncing: the ask's serial (0 none) and the frame to go back to. */
    p8(&o, p->rs_state == RS_ASKED ? p->rs_serial : 0);
    p32(&o, p->rs_from);
    /* The live copy's point (protocol 7): in every T_MERGED from the copy's
     * decision to its end, so no frame past it is final anywhere before
     * the console knows of it. */
    p8(&o, cp.open ? cp.serial : 0);
    p32(&o, cp.at);
    p8(&o, cp.targets);
    send_to(&p->addr, &o);
}

static void host_send_start(Peer *p);

/* Each joiner's T_MERGED when `due` (new final frames, or the resend's
 * time), and its start if it hasn't begun; a relayed joiner's T_MERGED
 * instead at once (4 ms after the last at the soonest) when there are final
 * frames it wasn't sent (about one a frame), else (a resend) its gap
 * (relay_gap_us). */
static void host_send_paced(int due, uint64_t t, int starts)
{
    uint64_t gap = relay_gap_us();

    for (int i = 0; i < PORTS; i++) {
        Peer *p = &peers[i];
        if (i == (int)host_port)
            continue;
        if (starts && due && p->used && !p->dropped && !p->playing)
            host_send_start(p); /* as before: a joiner's clock starts from it */
        if (link_relayed(i) ? t - p->sent_us < (final_through != p->sent_final ? RELAY_FRESH_US : gap) : !due)
            continue;
        host_send(p, i);
        p->sent_us = t;
        p->sent_final = final_through;
    }
}

/* A joiner's T_INPUT when `due`; through the server instead at once (4 ms
 * after the last at the soonest) when it has a pad not sent yet (one a
 * frame), else 24 ms after the last (a resend). */
static void join_send(void);
static void join_send_paced(int due, uint64_t t)
{
    static uint32_t sent_through;

    if (link_relayed((int)host_port) ? t - last_send_us < (input_through != sent_through ? RELAY_FRESH_US : RELAY_GAP_US) : !due)
        return;
    join_send();
    last_send_us = t;
    sent_through = input_through;
}

static void host_send_start(Peer *p)
{
    Buf o;
    header(&o, T_START);
    p8(&o, delay);
    p8(&o, start_mask);
    p64(&o, blob_hash);
    p8(&o, gdl_net_rollback_window > 0); /* rollback in the session, or lockstep */
    p8(&o, (unsigned)gdl_net_rollback_window); /* the session's window */
    p8(&o, (unsigned)sess_difficulty);         /* the session's options (gdl_net_session_prefs) */
    p8(&o, (unsigned)sess_mp);
    send_to(&p->addr, &o);
}

static void host_check_hashes(void)
{
    for (int i = 0; i < PORTS; i++) {
        Peer *p = &peers[i];
        unsigned k;
        if (!p->used || p->dropped || p->hash_done || !p->hash_frame)
            continue;
        k = (p->hash_frame / HASH_EVERY) % HASHES;
        if (hashes[k].frame != p->hash_frame)
            continue;
        p->hash_done = 1;
        p->differs = hashes[k].hash != p->hash;
        if (hashes[k].hash == p->hash) {
            checks_ok++;
            p->last_match = p->hash_frame;
            if (p->rs_state == RS_DONE && p->hash_frame > p->rs_after) {
                p->rs_state = RS_NONE;
                p->rs_last_ok = p->hash_frame;
                resyncs_ok++;
                say("player %d's game is back in step (state hash at frame %u matches)", i + 1,
                    (unsigned)p->hash_frame);
            }
            continue;
        }
        if (p->rs_state == RS_ASKED || (p->rs_state == RS_DONE && p->hash_frame <= p->rs_after))
            continue; /* sent before its resync */
        if (p->rs_state == RS_NONE && resync_on && desync_frame == UINT32_MAX && p->last_match &&
            (!p->rs_last_ok || p->hash_frame > p->rs_last_ok + RESYNC_AGAIN)) {
            p->rs_state = RS_ASKED;
            p->rs_serial = p->rs_serial % 15u + 1u;
            p->rs_from = p->last_match;
            p->rs_deadline = p->hash_frame + RESYNC_WAIT;
            say("DESYNC at frame %u: player %d's game differs (host %016llX, player %d %016llX); asking it to "
                "resync from frame %u",
                (unsigned)p->hash_frame, i + 1, (unsigned long long)hashes[k].hash, i + 1,
                (unsigned long long)p->hash, (unsigned)p->rs_from);
            continue;
        }
        if (p->rs_state == RS_DONE && resync_on && !host_rs_tried) {
            /* Every joiner's game differs from the host's (with one joiner:
             * its resync didn't help): the host's is likely the one that
             * went wrong, so it resyncs itself, from the earliest frame any
             * joiner last matched. */
            int all = 1;
            uint32_t from = UINT32_MAX;
            for (int j = 0; j < PORTS; j++)
                if (peers[j].used && !peers[j].dropped) {
                    all &= peers[j].differs;
                    if (peers[j].last_match < from)
                        from = peers[j].last_match;
                }
            if (all && from != UINT32_MAX && from) {
                host_rs_tried = 1;
                say("player %d's game still differs after its resync, and every player's differs from the "
                    "host's: the host resyncs its own from frame %u",
                    i + 1, (unsigned)from);
                gdl_net_resync_from = from;
                gdl_net_resync_want = 1;
                for (int j = 0; j < PORTS; j++)
                    if (peers[j].used && !peers[j].dropped) {
                        Peer *q = &peers[j];
                        q->rs_state = RS_DONE;
                        q->rs_after = q->hash_frame > host_hash_last ? q->hash_frame : host_hash_last;
                        q->rs_from = from;
                        q->rs_deadline = q->rs_after + RESYNC_WAIT;
                    }
                return;
            }
        }
        if (p->rs_state == RS_DONE)
            say("player %d's game still differs after its resync", i + 1);
        p->rs_state = RS_NONE;
        tell_desync(p->hash_frame, i, hashes[k].hash, p->hash);
    }
}

/* A resync that didn't happen, or didn't show matching hashes, in time. */
static void host_resync_tick(uint32_t n)
{
    if (host_rs_failed) {
        host_rs_failed = 0;
        for (int i = 0; i < PORTS; i++)
            if (peers[i].used && !peers[i].dropped && peers[i].rs_state != RS_NONE) {
                peers[i].rs_state = RS_NONE;
                tell_desync(peers[i].rs_from + HASH_EVERY, i, 0, 0);
            }
    }
    for (int i = 0; i < PORTS; i++) {
        Peer *p = &peers[i];
        if (!p->used || p->dropped || p->rs_state == RS_NONE || n <= p->rs_deadline + HASH_EVERY * 2)
            continue;
        say("player %d's resync didn't put its game back in step within %u frames", i + 1, RESYNC_WAIT);
        p->rs_state = RS_NONE;
        tell_desync(p->rs_from + HASH_EVERY, i, 0, 0);
    }
}

/* The joiner a packet is from: by the port in its header and the session
 * key, not by its address. When the address changed (a router's NAT gave
 * it a new port, or it came back on another), the host sends there from
 * now on. -1 for none of this session's. */
static int peer_of(const NetHeader *h, const struct sockaddr_in *from)
{
    Peer *p;

    if (h->key != key || h->peer == host_port || h->peer >= PORTS || !peers[h->peer].used)
        return -1;
    p = &peers[h->peer];
    /* After a takeover on a LAN, the old host's address isn't a joiner's
     * (a test proxy forwards the joiners' packets from it). */
    if (!same_addr(&p->addr, from) && !(term && !online && same_addr(from, &first_host_addr))) {
        say("player %u now sends from %s (was %s)", h->peer + 1, addr_str(from), addr_str(&p->addr));
        p->addr = *from;
    }
    return (int)h->peer;
}

/* A packet of another protocol, on the host: an older build gets an
 * answer it understands, saying why it can't join. Protocol 1 needs its
 * own; from protocol 2 on, a joiner that has said hello takes any packet
 * of another protocol from its host as "another build" (net_join), so a
 * T_REJECT in this protocol tells it. */
static void host_other(const NetHeader *h, const struct sockaddr_in *from)
{
    static uint64_t last;
    unsigned char out[16];
    size_t n = h->proto == 1 ? netw_proto1_answer(out, sizeof(out), h->type) : 0;

    if (h->type != T_FIND && h->type != T_HELLO)
        return;
    if (n) {
        send_raw(from, out, n);
    } else if (h->type == T_HELLO) {
        Buf o;
        netw_header(&o, T_REJECT, NETW_NO_PEER, 0);
        netw_p8(&o, NETW_REJECT_PROTO);
        send_raw(from, o.b, o.n);
    }
    if (h->type == T_HELLO && now_us() - last > 2000000u) {
        last = now_us();
        say("%s has a build with network protocol %u, this console %u: not let in (both need the same build)",
            addr_str(from), h->proto, (unsigned)NETW_PROTO);
    }
}

/* A joiner the host dropped (at the timeout) is still sending: its link
 * came back too late. Say so, once a second, so it goes back to its start
 * screen at once instead of waiting out its own timeout. */
static void tell_dropped(const struct sockaddr_in *to)
{
    static uint64_t last;
    Buf o;

    if (to->sin_family == 0 || now_us() - last < 1000000u)
        return;
    last = now_us();
    header(&o, T_BYE);
    p8(&o, NETW_BYE_DROPPED);
    send_to(to, &o);
}

/* Player i is on the way out: it lost the connection, or left. */
static void went(int i, int lost)
{
    went_known |= 1u << i;
    went_lost = lost ? went_lost | 1u << i : went_lost & ~(1u << i);
}

/* The next final frame's players against the last one's: the game layer
 * hears who left and who came (gdl_net_player_hook), not of this console's
 * own player. */
static void presence(unsigned was, unsigned now)
{
    uint64_t t = now_us();

    for (int i = 0; i < PORTS; i++) {
        unsigned b = 1u << i;
        int lost;
        if (!((was ^ now) & b))
            continue;
        lost = went_known & b ? (went_lost & b) != 0
                              : netwho_lost(t - final_us, mesh_with(i) ? t - mig.heard_us[i] : UINT64_MAX);
        went_known &= ~b;
        if (i != local_port && gdl_net_player_hook)
            gdl_net_player_hook(i, now & b ? GDL_NET_JOINED : lost ? GDL_NET_LOST : GDL_NET_LEFT);
    }
}
/* A LAN: where the last player who left each seat, or dropped out of it,
 * sent from. Another console may have the seat since (late_seat_open), and
 * a packet is known by its seat and the key: the old one's, back after a
 * cut, isn't the new one's from another address. */
static struct sockaddr_in out_addr[PORTS];

static void host_drop(int i, const char *why)
{
    Peer *p = &peers[i];
    p->dropped = 1;
    p->drop_frame = final_through + 1;
    out_addr[i] = p->addr;
    say("player %d %s (from frame %u on)", i + 1, why, (unsigned)p->drop_frame);
    /* It can't be the host any more (Best connection hosts): a handover to
     * it would be waited for without an end, the game standing still. */
    if (hand.cand == i)
        hand.cand = -1;
    if (hand.on && hand.to == i) {
        hand.on = 0;
        hand.to = -1;
        say("the handover to player %d is off; this console stays the host", i + 1);
    }
    rejoin_drop(i, 0);
}

/* One packet on the host, in a session. */
static int mig_newcomer(Buf *in, const NetHeader *h, const struct sockaddr_in *from);
static void host_replaced(int i);
static void host_to_joiner(int i, Buf *in);
static void join_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from);
static void host_pong(Peer *p, Buf *in);
static void chat_from_joiner(int i, Buf *in);
static void chat_heard(const NetHeader *h, Buf *in);
static void chat_tick(uint32_t n);

/* A T_MERGED's term (the top half of its fifth byte after the header) is
 * newer than this console's: takeovers come one at a time, modulo 16. */
static int merged_newer_term(const Buf *in)
{
    Buf peek = *in;
    unsigned tt, d;
    g32(&peek);
    g32(&peek);
    g8(&peek);
    tt = g8(&peek) >> 4;
    d = (tt - term) & 15u;
    return !peek.bad && d != 0 && d <= 8;
}

static void host_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from)
{
    int i;
    Peer *p;

    if (!online && h->key == key && h->peer < PORTS && peers[h->peer].used && !peers[h->peer].dropped &&
        same_addr(from, &out_addr[h->peer]) && !same_addr(from, &peers[h->peer].addr)) {
        if (!((mig.alone >> h->peer) & 1))
            tell_dropped(from);
        return;
    }
    i = peer_of(h, from);
    if (i < 0) {
        if (!mig_newcomer(in, h, from) && !late_packet(in, h, from))
            rejoin_refuse(h, from);
        return;
    }
    p = &peers[i];
    /* The handover (Best connection hosts) done: the new host's first
     * merged pads. This console plays on as a joiner. */
    if (h->type == T_MERGED && hand.on && i == hand.to) {
        host_to_joiner(i, in);
        join_packet(in, h, from);
        return;
    }
    /* The old host's merged pads, sent before it heard this console's
     * (a handover: it resends every 8 ms at the barrier until then): an
     * older term, nothing to do with this one. */
    if (h->type == T_MERGED && !merged_newer_term(in))
        return;
    /* Another console is the host now (a takeover while this one was
     * silent): its merged pads, or a joiner it dropped telling it so. */
    if ((h->type == T_MERGED || (h->type == T_BYE && in->left && in->r[0] == NETW_BYE_DROPPED)) && !p->dropped) {
        host_replaced(i);
        return;
    }
    if (p->dropped) {
        if (late_packet(in, h, from))
            return;
        if (((mig.alone >> i) & 1) && !p->join_frame)
            return; /* the old host, having given this console up too: each has its own game now */
        if (h->type == T_BYE && in->left && in->r[0] == NETW_BYE_DROPPED)
            host_replaced(i);
        tell_dropped(&p->addr);
        return;
    }
    p->heard_us = now_us();
    if (p->lost) {
        p->lost = 0;
        link_back(i);
        say("player %d is back%s", i + 1,
            !online ? "" : links[i].path == GDL_NET_PATH_DIRECT ? " (direct)" : " (through the server)");
    }
    if (h->type == T_BYE) {
        unsigned why = g8(in);
        char what[96];
        snprintf(what, sizeof(what), "left: %s", bye_reason(why));
        resume_until[i] = 0; /* a player who left can't reclaim the seat */
        went(i, 0);
        host_drop(i, what);
        return;
    }
    if (h->type == T_PONG) {
        host_pong(p, in);
        return;
    }
    if (h->type == T_SEATACK) {
        late_seat_ack(i, in);
        return;
    }
    if (h->type == T_CHAT) {
        chat_from_joiner(i, in);
        return;
    }
    if (copy_host_packet(i, in, h))
        return;
    if (h->type != T_INPUT)
        return;
    {
        uint32_t ack = g32(in), hf = g32(in);
        uint64_t hv = g64(in);
        uint32_t first = g32(in);
        unsigned count = g8(in);
        if (in->bad)
            return;
        p->playing = 1;
        p->late_go = 0;
        if (ack > p->acked && ack <= final_through)
            p->acked = ack;
        /* Only a newer hash: a late or doubled packet's older one was
         * checked already (counting it again made "checks matched" run
         * high over Wi-Fi). */
        if (hf && hf > p->hash_frame) {
            p->hash_frame = hf;
            p->hash = hv;
            p->hash_done = 0;
        }
        for (unsigned k = 0; k < count; k++) {
            GdlNetPad pad;
            uint32_t f = first + k;
            gpad(in, &pad);
            if (in->bad)
                return;
            if (f == p->have_through + 1 && f - final_through < RING / 2) {
                p->in[f & (RING - 1)] = pad;
                p->have_through = f;
            }
        }
        if (in->left >= NETW_INPUT_MESH_BYTES) {
            for (int k = 0; k < PORTS; k++)
                p->mesh_ms[k] = mesh_ms_read(g16(in));
            p->mesh_heard = !in->bad;
        }
        p->knows = in->left >= 6 && in->r[5] ? in->r[5] : -1;
        if (in->left >= 5) {
            unsigned done = g8(in);
            uint32_t after = g32(in);
            if (!in->bad && p->rs_state == RS_ASKED && done == p->rs_serial) {
                int i = (int)(p - peers);
                if (after == UINT32_MAX) {
                    say("player %d couldn't resync", i + 1);
                    p->rs_state = RS_NONE;
                    tell_desync(p->rs_from + HASH_EVERY, i, 0, 0);
                } else {
                    p->rs_state = RS_DONE;
                    p->rs_after = after;
                    say("player %d resynced; its state hashes after frame %u decide", i + 1, (unsigned)after);
                }
            }
        }
    }
}

/* Frames whose pads are all in are final; 1 if any became so. */
static int host_finalize(void)
{
    int any = 0;

    if (mode != 1)
        return 0; /* a joiner now (a handover): the new host merges */
    for (;;) {
        uint32_t f = final_through + 1;
        Merged *m = slot(f);
        if (f > own_through || (hand.on && f > hand.ft))
            break;
        for (int i = 0; i < PORTS; i++)
            if (peers[i].used && !peers[i].dropped && peers[i].have_through < f)
                return any;
        memset(m, 0, sizeof(*m));
        m->frame = f;
        m->final = 1;
        m->mask = (uint8_t)(1u << host_port);
        m->pad[host_port] = own[f & (RING - 1)];
        for (int i = 0; i < PORTS; i++)
            if (peers[i].used && !(peers[i].dropped && f >= peers[i].drop_frame) && f >= peers[i].join_frame) {
                m->mask |= (uint8_t)(1u << i);
                m->pad[i] = peers[i].in[f & (RING - 1)];
            }
        presence(slot(final_through)->mask, m->mask);
        final_through = f;
        final_us = now_us();
        any = 1;
    }
    return any;
}

/* Session stats ------------------------------------------------------------- */

/* A frame's end: entered at `in`, its pads were all here at `have`, and it
 * went on at `out`. The wait is the part of it after the frame's time. */
static uint64_t frame_stats(uint32_t n, uint64_t in, uint64_t have, uint64_t out, int lead_there, int lead_here)
{
    uint64_t from = in > deadline_us ? in : deadline_us;
    uint64_t wait = have > from ? have - from : 0, gap = ss.last_us ? out - ss.last_us : 0;

    if (!ss.frames) {
        ss.start_us = out;
        ss.first = n;
        ss.delay_start = delay;
        ss.sync_min = ss.sync_max = sync_us;
        ss.dry_start = gdl_net_audio_dry ? gdl_net_audio_dry() : 0;
    }
    ss.frames++;
    if (wait > 1000u) {
        ss.waits++;
        ss.wait_us += wait;
        if (wait > FRAME_US)
            ss.waits_big++;
        if (wait > ss.wait_max_us)
            ss.wait_max_us = wait;
    }
    if (ss.last_us) {
        unsigned ms = (unsigned)(gap / 1000u);
        ss.gaps[ms < 63 ? ms : 63]++;
        if (gap > 50000u)
            ss.hitches++;
        if (gap > ss.gap_max_us)
            ss.gap_max_us = gap;
    }
    ss.last_us = out;
    if (sync_us < ss.sync_min)
        ss.sync_min = sync_us;
    if (sync_us > ss.sync_max)
        ss.sync_max = sync_us;
    if (wait_log)
        fprintf(wait_log, "%u %u %u %d %d %d %u\n", (unsigned)n, (unsigned)wait, (unsigned)gap, lead_there,
                lead_here, sync_us, delay);
    return wait;
}

/* At frame n (before its pad is read): a raise due now takes effect. The
 * frames between the old delay's last pad and the new one's first play
 * that last pad again; `ring` is this console's own pads. */
static void raise_apply(uint32_t n, GdlNetPad *ring)
{
    GdlNetPad last;

    if (raise_to <= delay || n < raise_frame)
        return;
    if (n != raise_frame)
        say("frame %u: the delay raise was due at frame %u", (unsigned)n, (unsigned)raise_frame);
    last = ring[(n + delay - 1) & (RING - 1)];
    for (uint32_t f = n + delay; f < n + raise_to; f++)
        ring[f & (RING - 1)] = last;
    say("frame %u: the delay is now %u frames (was %u)", (unsigned)n, raise_to, delay);
    delay = raise_to;
    ss.raises++;
}

/* On the host, after each frame: waits that add up in a window raise the
 * delay a frame, up to raise_max. */
static void raise_check(uint32_t n, uint64_t wait)
{
    static uint32_t lockstep_at; /* rollback: the last frame that couldn't run ahead */
    if (gdl_net_rollback_window > 0 && gdl_net_run_ahead <= 0)
        lockstep_at = n;
    if (!raise_max || n < RAISE_WINDOW || delay >= raise_max || raise_to > delay)
        return;
    /* After a raise, the waits that brought it (a stall goes on a while)
     * don't count again: the new delay gets RAISE_COOL frames first. */
    if (raise_frame && n < raise_frame + RAISE_COOL)
        return;
    if (gdl_net_rollback_window > 0) {
        /* With rollback, a frame that may not run ahead (a menu, a load, a
         * nested loop, rollback's barriers: lockstep by design) waits for
         * the real pads as it should. The first frames after one (a load)
         * wait while the slower consoles finish it: their load, not a
         * delay too short. Nor does a hitch longer than two frames (a
         * texture upload, a console's load): a frame more of delay would
         * have hidden 34 ms of it, no more. Only gameplay frames that keep
         * waiting a little past the window say the delay is short. */
        if (gdl_net_run_ahead <= 0 || n < lockstep_at + RAISE_SETTLE || wait > 2u * FRAME_US)
            return;
    }
    if (n - rw_start >= RAISE_WINDOW) {
        rw_start = n;
        rw_waits = 0;
        rw_wait_us = 0;
    }
    if (wait <= 1000u)
        return;
    rw_waits++;
    rw_wait_us += wait;
    if (rw_waits < 2 || rw_wait_us < RAISE_WAIT_US)
        return;
    /* No merged pads have gone out for this frame yet, so every T_MERGED
     * that carries it says so too. With rollback a console may already
     * run up to the window past the last final frame: the raise comes after
     * that, so every console starts it at the same frame. */
    raise_frame = final_through + 2 + (gdl_net_rollback_window > 0 ? (uint32_t)gdl_net_rollback_window : 0);
    raise_to = delay + 1;
    say("frame %u: %u waits for pads, %u ms, in %u frames: the delay goes to %u frames at frame %u", (unsigned)n,
        rw_waits, (unsigned)(rw_wait_us / 1000), (unsigned)(n - rw_start + 1), raise_to, (unsigned)raise_frame);
    rw_start = raise_frame + RAISE_COOL;
    rw_waits = 0;
    rw_wait_us = 0;
}

/* The delay picked again when a player joins mid-game (docs/netplay.md,
 * "Joining mid-game"): the host pings the new player as the lobby does
 * (T_PING, PINGS of them, PING_EVERY_US apart) once it plays, then takes the
 * delay for the worst round trip of every player's, as at the start. A
 * delay that comes out higher goes in as a raise does (every T_MERGED
 * carries it and its frame, so every console starts it at the same frame);
 * a lower one is left: the delay never goes down mid-session. Only a delay
 * from the pings, and not with GDL_NET_RAISE=0. */
static unsigned delay_pick(uint32_t rtt_us, int window);
static uint32_t peer_p90(const Peer *p);
static struct {
    int seat;          /* the player joined mid-game being pinged (0 none) */
    uint64_t since_us; /* when it began */
} repick;

static void repick_check(uint32_t n)
{
    Peer *p;
    uint64_t t = now_us();
    uint32_t worst = 0;
    int who = -1;
    unsigned d;

    if (!repick.seat)
        return;
    p = &peers[repick.seat];
    if (mode != 1 || !p->used || p->dropped || !delay_auto || raise_setting == 0) {
        repick.seat = 0;
        return;
    }
    if (p->rtt_n < PINGS && t - repick.since_us < PING_WAIT_US) {
        if (t - p->last_ping >= PING_EVERY_US) {
            Buf o;
            p->last_ping = t;
            header(&o, T_PING);
            p32(&o, ++p->ping_seq);
            p->ping_sent[p->ping_seq % 64] = t;
            p->ping_back[p->ping_seq % 64] = 0;
            p64(&o, t);
            p16(&o, 0xFFFFu);
            p8(&o, delay);
            send_to(&p->addr, &o);
        }
        return;
    }
    /* A raise already on its way, a takeover or a hand-over: wait. */
    if (raise_to > delay || mig.on || hand.on)
        return;
    for (int i = 0; i < PORTS; i++) {
        uint32_t q;
        if (!peers[i].used || peers[i].dropped)
            continue;
        q = peer_p90(&peers[i]);
        if (q == UINT32_MAX && i == repick.seat)
            q = NO_PING_US;
        if (q != UINT32_MAX && q >= worst) {
            worst = q;
            who = i;
        }
    }
    repick.seat = 0;
    if (who < 0)
        return;
    d = delay_pick(worst, gdl_net_rollback_window);
    if (d > DELAY_MAX)
        d = DELAY_MAX;
    if (d <= delay) {
        say("frame %u: a player joined; the delay stays %u frames (the slowest round trip, player %d's, %u ms)",
            (unsigned)n, delay, who + 1, (unsigned)((worst + 500) / 1000));
        return;
    }
    /* As raise_check: from past every frame any console may have run. */
    raise_frame = final_through + 2 + (gdl_net_rollback_window > 0 ? (uint32_t)gdl_net_rollback_window : 0);
    raise_to = d;
    say("frame %u: a player joined: the delay goes to %u frames at frame %u (the slowest round trip, player %d's, "
        "%u ms)",
        (unsigned)n, raise_to, (unsigned)raise_frame, who + 1, (unsigned)((worst + 500) / 1000));
    rw_start = raise_frame + RAISE_COOL;
    rw_waits = 0;
    rw_wait_us = 0;
}

/* The gap below which `pct` percent of the frames' gaps are, in ms. */
static unsigned gap_pct(unsigned pct)
{
    uint64_t total = 0, run = 0;
    for (int i = 0; i < 64; i++)
        total += ss.gaps[i];
    for (int i = 0; i < 64; i++) {
        run += ss.gaps[i];
        if (total && run * 100 >= total * pct)
            return (unsigned)i;
    }
    return 63;
}

static void stats_line(char *s, size_t len)
{
    unsigned long dry = gdl_net_audio_dry ? gdl_net_audio_dry() - ss.dry_start : 0;
    double secs = ss.frames ? (double)(ss.last_us - ss.start_us) / 1e6 : 0;
    snprintf(s, len,
             "%u frames (%.0f s), delay %u%s%s, round trip %u ms; waits %u (%u over a frame, %.0f ms in all, longest "
             "%u ms); frame gaps p50 %u ms, p99 %u ms, longest %u ms, %u over 50 ms; time sync %+d..%+d us; sound "
             "ran dry %lu",
             (unsigned)ss.frames, secs, delay, mode != 1 ? " (the host's)" : delay_auto ? " (auto)" : "",
             ss.raises ? " (raised)" : "",
             (unsigned)((ss.rtt_us + 500) / 1000), (unsigned)ss.waits, (unsigned)ss.waits_big, ss.wait_us / 1000.0,
             (unsigned)(ss.wait_max_us / 1000), gap_pct(50), gap_pct(99), (unsigned)(ss.gap_max_us / 1000),
             (unsigned)ss.hitches, ss.sync_min, ss.sync_max, dry);
}

/* At the session's end: the stats in the log and in <user>/netplay-stats.txt. */
static void stats_end(void)
{
    char line[512], path[1100];
    FILE *f;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);

    if (ss.said_end || !ss.frames)
        return;
    ss.said_end = 1;
    stats_line(line, sizeof(line));
    say("session stats (%s): %s", mode == 1 ? "host" : "joiner", line);
    if (wait_log)
        fflush(wait_log);
    snprintf(path, sizeof(path), "%s/netplay-stats.txt", report_dir[0] ? report_dir : ".");
    f = fopen(path, "a");
    if (f)
        fseek(f, 0, SEEK_END); /* MSVC's append starts at 0 until a write */
    if (f && ftell(f) > 256 * 1024) { /* a line a session: keep it small */
        fclose(f);
        f = fopen(path, "w");
    }
    if (!f)
        return;
    fprintf(f, "%04d-%02d-%02d %02d:%02d %s %s: %s; sim %s\n", tm ? tm->tm_year + 1900 : 0,
            tm ? tm->tm_mon + 1 : 0, tm ? tm->tm_mday : 0, tm ? tm->tm_hour : 0, tm ? tm->tm_min : 0, GDL_NET_BUILD,
            mode == 1 ? "host" : "joiner", line, sim_session[0] ? sim_session : "-");
    fclose(f);
}

static void mig_host_tick(void);
static void best_tick(uint32_t n);

/* The host, every pass of a frame's wait and of rollback's barrier
 * (gdl_net_wait_final): the joiners gone quiet. 1 if one was dropped: look
 * again at what can be final before saying who the wait is for, as it may
 * have been for that one alone. */
static int host_lost_check(uint32_t n, uint64_t t)
{
    int dropped = 0;

    for (int i = 0; i < PORTS; i++) {
        Peer *p = &peers[i];
        if (!p->used || p->dropped)
            continue;
        /* Lost: the host keeps sending (the link may come back, from
         * another address too), online asks the server to introduce
         * both sides again (a fresh punch, else the relay), and drops
         * it only at the timeout. Lockstep holds everyone meanwhile. */
        if (!p->lost && t - p->heard_us > (p->have_through > delay ? LOST_US : START_GRACE_US)) {
            p->lost = 1;
            say("player %d: nothing heard for %u s at frame %u; the link is lost (dropped after %u s)", i + 1,
                (unsigned)(LOST_US / 1000000u), (unsigned)n, (unsigned)(timeout_us / 1000000u));
        }
        if (p->lost)
            online_reintro(i);
        if (t - p->heard_us > timeout_us) {
            char what[96];
            snprintf(what, sizeof(what), "dropped: nothing heard for %u s", (unsigned)(timeout_us / 1000000u));
            if (online && gdl_resume_present(resume_token[i]))
                resume_until[i] = t + RESUME_FOR_US;
            went(i, 1);
            host_drop(i, what);
            dropped = 1;
        }
    }
    return dropped;
}

/* Who the host's frame n waits for, after "Waiting for ": "player 3" or
 * "players 3, 4". "another player" when every pad is here (one just coming
 * in). */
static void host_waits_for(char *out, size_t cap, uint32_t n)
{
    unsigned in = 0, late = 0;

    for (int i = 0; i < PORTS; i++)
        if (peers[i].used && !peers[i].dropped) {
            in |= 1u << i;
            if (peers[i].have_through < n)
                late |= 1u << i;
        }
    netwho_waiting(out, cap, 1, in | 1u << local_port, late);
}

/* The host's notice, waiting for who. */
static void host_notice(uint64_t waited, const char *who, uint32_t n)
{
    char shown[64], line[96];
    int lost = 0;

    for (int i = 0; i < PORTS; i++)
        if (peers[i].used && !peers[i].dropped && peers[i].have_through < n)
            lost |= peers[i].lost;
    snprintf(shown, sizeof(shown), "Waiting for %s", who);
    line[0] = 0;
    if (lost)
        snprintf(line, sizeof(line), "The connection was lost; it drops out after %u s.",
                 (unsigned)(timeout_us / 1000000u));
    notice(waited, shown, line);
}

static void host_frame(uint32_t n)
{
    uint64_t waited_from = 0, told = 0, t_in = now_us(), have = 0, late = 0;

    best_tick(n);

    /* A frame run again after a rollback's jump back (src/game/rollback.c)
     * already read and sent its pad: the same pad stays. */
    if ((int32_t)(n + delay - own_through) > 0 || !gdl_net_rollback_window) {
        raise_apply(n, own);
        local_pad(&own[(n + delay) & (RING - 1)]);
        own_through = n + delay;
    }
    if (n % HASH_EVERY == 0 && gdl_net_hash && (!gdl_net_rollback_window || n >= 2 * HASH_EVERY)) {
        uint32_t hf = gdl_net_rollback_window && gdl_net_hash_at ? n - HASH_EVERY : n;
        unsigned k = (hf / HASH_EVERY) % HASHES;
        hashes[k].frame = hf;
        hashes[k].hash = hf != n ? gdl_net_hash_at(hf) : gdl_net_hash();
        host_hash_last = hf;
    }
    host_resync_tick(n);
    {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        int r;
        for (int k = 0; k < READ_MAX && (r = recv_one(&in, &h, &from, 0)) != 0; k++)
            if (r == 1)
                host_packet(&in, &h, &from);
            else if (r == -1)
                host_other(&h, &from);
    }
    /* How far ahead of need each joiner's pads are (its time sync). */
    for (int i = 0; i < PORTS; i++)
        if (peers[i].used && !peers[i].dropped)
            peers[i].lead = (int)((int64_t)peers[i].have_through - (int64_t)n);
    for (;;) {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t = now_us();
        int progress, r;

        for (int k = 0; k < READ_MAX && (r = recv_one(&in, &h, &from, 0)) != 0; k++)
            if (r == 1)
                host_packet(&in, &h, &from);
            else if (r == -1)
                host_other(&h, &from);
        host_check_hashes();
        late_tick();
        {
            int lost = 0;
            for (int i = 0; i < PORTS; i++)
                lost |= peers[i].used && !peers[i].dropped && peers[i].lost;
            online_keepalive(lost);
            punch_tick();
            room_tick(); /* the server's list: "In a game" */
            mig_host_tick();
        }
        if (mode != 1)
            return; /* the handover is done: gdl_net_frame goes on as a joiner */
        progress = host_finalize();
        t = now_us();
        mid_frame(t, 0);
        {
            int due = progress || t - last_send_us >= 8000u;
            host_send_paced(due, t, 1);
            if (due)
                last_send_us = t;
        }
        if (host_lost_check(n, t))
            continue;
        if (final_through + (uint32_t)gdl_net_run_ahead >= n && !have)
            have = t;
        if (final_through + (uint32_t)gdl_net_run_ahead >= n && t >= deadline_us) {
            int lead = 64;
            for (int i = 0; i < PORTS; i++)
                if (peers[i].used && !peers[i].dropped && peers[i].lead < lead)
                    lead = peers[i].lead;
            late = frame_stats(n, t_in, have, t, lead, 0);
            break;
        }
        if (final_through < n) {
            char text[64];
            if (!waited_from)
                waited_from = t;
            host_waits_for(text, sizeof(text), n);
            if (t - waited_from > 1000000u && t - told > 2000000u) {
                say("frame %u: waiting for %s", (unsigned)n, text);
                told = t;
            }
            host_notice(t - waited_from, text, n);
            if (t - waited_from > 100000u)
                pump_events();
        }
        {
            uint64_t wait = final_through + (uint32_t)gdl_net_run_ahead >= n ? deadline_us - t : 2000u;
            if (wait > 2000u)
                wait = 2000u;
            wait = mid_frame(t, wait);
            if ((r = recv_one(&in, &h, &from, wait ? wait : 1)) == 1)
                host_packet(&in, &h, &from);
            else if (r == -1)
                host_other(&h, &from);
        }
    }
    repick_check(n);
    raise_check(n, late);
}

/* Joiner ------------------------------------------------------------------------ */

static void join_send(void)
{
    Buf o;
    uint32_t first = host_acked + 1;
    size_t at;
    unsigned count = 0;

    header(&o, T_INPUT);
    p32(&o, final_through);
    p32(&o, pend_hash_frame);
    p64(&o, pend_hash);
    p32(&o, first);
    at = o.n;
    p8(&o, 0);
    for (uint32_t f = first; f <= input_through && count < WINDOW && netw_room(&o) >= NETW_PAD_BYTES; f++) {
        ppad(&o, &mine[f & (RING - 1)]);
        count++;
    }
    o.b[at] = (unsigned char)count;
    /* Its round trips to the other joiners (Best connection hosts). */
    for (int k = 0; k < PORTS; k++)
        p16(&o, mesh_ms_wire(mesh_ms_here(k)));
    /* Resyncing: the last ask done, and its last hash frame sent before. */
    p8(&o, rs_done);
    p32(&o, rs_done_after);
    p8(&o, NETW_KNOWS_FIRST_SEAT);
    send_to(&host_addr, &o);
}

/* Back to the start screen (docs/netplay.md, "Leaving"): the socket and the
 * room go first, so a console starting again finds its port free, then the
 * start screen's hook starts the game again at its start screen. Without
 * the hook (the boot path, tests) the game exits with `code`. */
static void to_title(int code, const char *next)
{
    fflush(stdout);
    if (gdl_net_title_hook) {
        gdl_net_close(next != NULL && online);
        gdl_net_title_hook(code, next);
    }
    exit(code);
}

/* The session is over on this joiner: say why, show it until a press,
 * then back to the start screen. */
static void join_end(int code, const char *title, const char *line)
{
    say("%s; the session is over", title);
    stats_end();
    say_sizes();
    active = 0;
    fflush(stdout);
    if (gdl_net_end_hook)
        gdl_net_end_hook(title, line);
    to_title(code, NULL);
}

/* Joining again (docs/netplay-joining.md, "The host stops while a newcomer
 * is getting the game") ----------------------------------------------------------
 *
 * Only the host knows a console joining a game under way. When that host
 * leaves or goes silent, the others play on with a new one (Host migration)
 * that has never heard of this console, so it joins again through the new
 * host, by itself. While it is still in the lobby's loop (join_lobby) it
 * asks again at once. Once its game has started, the game starts again
 * (to_title) with GDL_NET_REJOIN, which says how often it has done so and
 * where to ask: on a LAN each player's address (any may be the host now),
 * online its own place in the room, which it takes along. From then on what
 * may still change ("the game has started", a room without a host, no
 * answer) is waited out for AGAIN_FOR_US. */

/* The players the game goes on with when its host is gone: as the host last
 * told (T_ROSTER), or once this console plays, the last final frame's. */
static int again_others(void)
{
    unsigned in = active && !cu.on ? slot(final_through)->mask & ~mig.gone : lobby.in_mask;
    return (int)bits4(in & ~(1u << local_port) & ~(1u << host_port));
}

/* A player for less than AGAIN_NEW frames. */
static int only_just_in(void)
{
    return cu.j && final_through < cu.j + AGAIN_NEW;
}

/* Whether there is a game to join again: `others` players or more left in
 * it (a host that said goodbye leaves it to one; a silent one counts for
 * the takeover's majority, so it needs two), and a way to reach them. */
static int again_can(int others)
{
    int known = 0;

    for (int k = 0; k < PORTS; k++)
        known |= k != local_port && mates[k].known;
    return again.n < AGAIN_MAX && again_others() >= others && (online ? room_state == 1 : known);
}

/* A host's goodbye after which the others may play on. */
static int again_bye(unsigned why)
{
    return why == NETW_BYE_HANDOVER || why == NETW_BYE_HOST_ENDED || why == NETW_BYE_LOBBY;
}

/* A LAN: where the players are, the host this console came through too (it
 * may be back). */
static void again_places(void)
{
    again.at_n = 0;
    for (int k = 0; k < PORTS && !online; k++)
        if (k != local_port && mates[k].known)
            again.at[again.at_n++] = mates[k].addr;
    if (!online && again.at_n < PORTS)
        again.at[again.at_n++] = host_addr;
}

static void again_restart(const char *why)
{
    static char next[400];
    size_t n;

    say("the host is gone while this console was joining (%s): starting again to join through the new one", why);
    if (gdl_net_notice_hook)
        gdl_net_notice_hook("The host left", "Joining the game again.");
    send_bye(NETW_BYE_LEFT); /* heard, if the host is there after all */
    again_places();
    if (online) {
        snprintf(next, sizeof(next), "join-online;GDL_NET_ROOM=%s;GDL_NET_REJOIN=%u:%u:%016llx:%u", room_code,
                 again.n + 1, (unsigned)room_handle, (unsigned long long)room_key, room_peer);
    } else {
        n = (size_t)snprintf(next, sizeof(next), "join;GDL_NET_REJOIN=%u", again.n + 1);
        for (int k = 0; k < again.at_n; k++) {
            uint32_t ip = ntohl(again.at[k].sin_addr.s_addr);
            n += (size_t)snprintf(next + n, sizeof(next) - n, ",%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255,
                                  (ip >> 8) & 255, ip & 255, (unsigned)ntohs(again.at[k].sin_port));
        }
    }
    stats_end();
    say_sizes();
    active = 0;
    to_title(0, next);
}

/* The same in the lobby's loop, where nothing of the game has started. */
static int again_lobby(const char *why)
{
    Buf o;

    say("the host is gone while this console was joining (%s): joining again through the new one", why);
    header(&o, T_BYE);
    p8(&o, NETW_BYE_CANCEL);
    send_to(&host_addr, &o);
    again_places();
    again.n++;
    again.until_us = now_us() + AGAIN_FOR_US;
    again.waits = 0;
    return JOIN_AGAIN;
}

/* GDL_NET_REJOIN, for this process's first session only: the player may
 * start others from the start screen. */
static void again_read(void)
{
    static int used;
    const char *s = used ? "" : setting("GDL_NET_REJOIN", "");
    unsigned n = 0, handle = 0, place = 0;
    unsigned long long k = 0;

    used = 1;
    memset(&again, 0, sizeof(again));
    if (mode != 2 || sscanf(s, "%u", &n) != 1 || n < 1 || n > AGAIN_MAX)
        return;
    if (online && sscanf(s, "%u:%u:%llx:%u", &n, &handle, &k, &place) == 4 && k && handle <= 0xFFFF && place < PORTS) {
        again.member = 1;
        again.handle = (uint16_t)handle;
        again.room_key = k;
        again.place = place;
    }
    for (const char *a = strchr(s, ','); !online && a && again.at_n < PORTS; a = strchr(a + 1, ',')) {
        char one[24];
        snprintf(one, sizeof(one), "%.*s", (int)strcspn(a + 1, ","), a + 1);
        if (parse_ip(one, &again.at[again.at_n], udp_port) == 0)
            again.at_n++;
    }
    if (!online && !again.at_n)
        return;
    again.n = n;
    again.until_us = now_us() + AGAIN_FOR_US;
    say("joining the game again (time %u): its host left while this console was joining", n);
}

/* Between two tries, a pause, longer each time (the server takes ten joins
 * a minute from an address). 0 to ask again, 1 when the player backs out,
 * -1 when the time is up: refused then says what the last answer was. */
static int again_wait(void)
{
    static const unsigned char secs[] = {1, 2, 3, 5, 8};
    uint64_t start = now_us(), pause = secs[again.waits < sizeof(secs) ? again.waits : sizeof(secs) - 1] * 1000000u;

    again.waits++;
    if (start + pause >= again.until_us) {
        say("couldn't join the game again in %u s", (unsigned)(AGAIN_FOR_US / 1000000u));
        if (!refused)
            refuse(REFUSED_LOST);
        return -1;
    }
    refused = REFUSED_NONE;
    lobby.stage = GDL_NET_JOINING;
    while (now_us() - start < pause) {
        if (lobby_events() == GDL_NET_CANCEL)
            return 1;
        SDL_Delay(5);
    }
    return 0;
}

/* The server's refusals that may pass while the game changes hosts: no
 * answer, one ask too many, a room with no host yet (as a closed one). */
static int again_room_error(void)
{
    return again.n && (room_state == 0 || room_error == 4 || room_error == 5 || room_error == S_ERR_LOCKED);
}

/* A frame final here already, merged again by the host (a resend): it must
 * be the same. A different one means two consoles merged it (the merged
 * history forked, as a handover once did): said once, with the frame. */
static void merged_check(uint32_t f, const Merged *m)
{
    static int said;
    const Merged *have = slot(f);
    int differ;

    if (said || have->frame != f || !have->final)
        return;
    differ = have->mask != m->mask;
    for (int i = 0; i < PORTS && !differ; i++)
        if (m->mask & (1u << i))
            differ = memcmp(&have->pad[i], &m->pad[i], sizeof(m->pad[i])) != 0;
    if (!differ)
        return;
    said = 1;
    say("frame %u came again from the host merged otherwise than it is final here (players %x, here %x): the "
        "merged history forked", (unsigned)f, m->mask, have->mask);
}

/* A joiner: the seat of a player on the way in, a bit, from its characters
 * (T_SEATRECS) to its first final frame. */
static unsigned coming;

/* Frame f's merged pads, when it is the next one: final here. */
static void take_merged(uint32_t f, Merged *m)
{
    uint8_t was;

    if (f <= final_through) {
        merged_check(f, m);
        return;
    }
    if (f != final_through + 1)
        return;
    was = slot(final_through)->mask;
    presence(was, m->mask); /* before this frame is the last final one: it asks how long that took */
    m->frame = f;
    m->final = 1;
    *slot(f) = *m;
    final_through = f;
    final_us = now_us();
    coming &= ~(unsigned)m->mask;
    mesh_final(f, m);
    for (int i = 0; i < PORTS; i++)
        if ((was & ~m->mask) & (1u << i))
            say("player %d dropped out (from frame %u on)", i + 1, (unsigned)f);
}

static int mig_possible(void);
static void mig_start(const char *why);
static void mig_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from);
static void mig_adopt(Buf *in, const NetHeader *h);
static void mig_tick(void);
static void seat_recv_new_host(void);

/* Host migration (docs/netplay.md, "Host migration") ----------------------------
 *
 * When the host leaves (T_BYE: it quit, closed the game or handed it over)
 * or goes quiet for MIG_SILENT_US, the joiners agree a new host among
 * themselves (T_MIGRATE, over the mesh's addresses; online through the
 * server where no direct path was made). Each says the host is gone
 * (VOTE) to every other; once every joiner it heard from lately has said
 * so, the lowest-numbered one claims the host's place (CLAIM) for the
 * next term. Each answers with its last final frame and the merged frames
 * past the claimant's (ACK): merged pads are the same everywhere, so
 * whoever got furthest fills the gap. The claimant is then the host from
 * S, the first frame nobody had merged pads for. The old host, and a
 * joiner that didn't answer, are out from S as a joiner the host drops
 * is, so every console runs the same frames. Its T_MERGED carry the new
 * term: a joiner that hears one from another joiner takes that one as its
 * host (mig_adopt). An old host that comes back hears it was replaced
 * (T_BYE dropped) and stops. Needs the mesh (rollback; GDL_NET_MESH=0
 * turns both off): without it a host leaving ends the session as before. */
#define MIG_SILENT_US 3000000u
#define MIG_EVERY_US 100000u
#define MIG_VOTE_US 1000000u      /* a vote not said again in this long is withdrawn */
#define MIG_GRACE_US 500000u      /* the others' votes, after this console's own, before choosing */
#define MIG_ACK_WAIT_US 2000000u  /* a joiner that doesn't answer the claim in this long is out from S */
#define MIG_TELL_US 120000000u    /* the new host tells the old one it was replaced, this long */
#define MIG_SAY_US 4000000u
#define MIG_ALONE_US 500000u      /* one player left: it goes on alone this long before the timeout */
#define MIG_SERVER_US 5500000u    /* ... online only once the server has answered this long (asked every 3 s) */

static int mig_possible(void)
{
    return mode == 2 && active && mesh_on && gdl_net_rollback_window > 0;
}

/* The joiners still in, this one too: the last final frame's players
 * without the host and those gone. */
static unsigned mig_left(void)
{
    return slot(final_through)->mask & ~(1u << host_port) & ~mig.gone;
}

static int mig_addr(int k, struct sockaddr_in *a)
{
    if (online) {
        stand_in(a, (unsigned)k); /* direct when punched, else through the server */
        return 1;
    }
    if (!mates[k].known)
        return 0;
    *a = mates[k].addr;
    return 1;
}

static void mig_head(Buf *o, unsigned what)
{
    header(o, T_MIGRATE);
    p8(o, what);
    p8(o, term + 1);
    p8(o, host_port);
    p32(o, final_through);
}

static void mig_reset(void)
{
    mig.on = 0;
    mig.votes = mig.acked = 0;
    mig.cand = -1;
    mig.small_said = 0;
    mig.skip = 0;
    mig.silent = 0;
    mig.handoff_to = 0;
    mig.answered = 0;
}

static void mig_send_all(unsigned what)
{
    unsigned left = mig_left();
    for (int k = 0; k < PORTS; k++) {
        struct sockaddr_in a;
        Buf o;
        if (k == local_port || !((left >> k) & 1) || !mig_addr(k, &a))
            continue;
        mig_head(&o, what);
        /* Joining mid-game, not yet at its first frame: the others don't
         * know of it, so its vote says when it plays (mig_newcomer). */
        if (what == NETW_MIGRATE_VOTE && cu.j > final_through && !((slot(final_through)->mask >> local_port) & 1))
            p32(&o, cu.j);
        send_to(&a, &o);
    }
}

/* To the claimant k: this console's last final frame, the delay raise and
 * desync it knows of, and its merged frames from `first` on. */
static void mig_ack(int k, uint32_t first)
{
    struct sockaddr_in a;
    Buf o;
    size_t at;
    unsigned count = 0;

    if (!mig_addr(k, &a))
        return;
    mig_head(&o, NETW_MIGRATE_ACK);
    p8(&o, raise_to);
    p32(&o, raise_frame);
    p32(&o, desync_frame);
    p32(&o, first);
    at = o.n;
    p8(&o, 0);
    for (uint32_t f = first; f <= final_through && final_through - f < RING / 2 && count < WINDOW; f++) {
        Merged *m = slot(f);
        if (m->frame != f || !m->final || netw_room(&o) < NETW_MERGED_FRAME(bits4(m->mask)))
            break;
        p8(&o, m->mask);
        for (int i = 0; i < PORTS; i++)
            if (m->mask & (1u << i))
                ppad(&o, &m->pad[i]);
        count++;
    }
    o.b[at] = (unsigned char)count;
    send_to(&a, &o);
}

static void mig_start(const char *why)
{
    int silent = strcmp(why, "is silent") == 0;
    if (mig.on) {
        if (!silent)
            mig.silent = 0; /* it said goodbye after all: it is gone */
        return;
    }
    mig.silent = silent;
    mig.on = 1;
    mig.since_us = now_us();
    mig.last_us = 0;
    mig.cand = -1;
    mig.votes |= 1u << local_port;
    say("the host (player %u) %s at frame %u; choosing a new host among the players left", host_port + 1, why,
        (unsigned)final_through);
}

static void promote_begin(void);

/* The silent host had one other player, this console. Nobody is left to
 * agree with, so it waits as long as the session would have lasted anyway:
 * the host may come back until then. Then it goes on alone. Online only
 * once the server has answered it for a while: else the lost link is this console's own,
 * and the host still has the game. The server moves the room here
 * (S_PROMOTE), so a host that was only cut off ends when it is back. On a
 * LAN nothing says whose link it was, and each goes on alone. */
static int mig_alone(unsigned left, uint64_t t)
{
    return mig.silent && left == 1u << local_port && t - host_heard_us + MIG_ALONE_US > timeout_us &&
           (!online || (room_state == 1 && srv_ver >= 2 && t - keep_echo_us < KEEP_RUN_US && keep_run_us &&
                        keep_echo_us - keep_run_us >= MIG_SERVER_US &&
                        keep_echo_us >= host_heard_us + MIG_SERVER_US));
}

/* This console is the host from S = the frame after its last final one. */
static void mig_become_host(int planned)
{
    uint32_t s = final_through + 1;
    unsigned old = host_port, in = slot(final_through)->mask;
    uint64_t t = now_us();

    term++;
    memset(peers, 0, sizeof(peers));
    for (int i = 0; i < PORTS; i++) {
        Peer *p = &peers[i];
        int answered = planned || ((mig.acked >> i) & 1);
        if (i == local_port || !((in >> i) & 1))
            continue;
        p->used = 1;
        p->playing = 1;
        p->rollback = 1;
        p->rollback_window = gdl_net_rollback_window;
        p->heard_us = t;
        p->have_through = final_through;
        p->acked = answered && mig.ack_ft[i] < final_through ? mig.ack_ft[i] : final_through;
        if (online)
            stand_in(&p->addr, (unsigned)i);
        else if (mates[i].known)
            p->addr = mates[i].addr;
        if (i == (int)old)
            p->addr = host_addr; /* the old host's own (a LAN: as this console reached it) */
        out_addr[i] = p->addr;
        if (planned)
            continue; /* everyone plays on, the old host too */
        if (i == (int)old || !answered) {
            p->dropped = 1;
            p->drop_frame = s;
            went(i, i != (int)old || mig.silent);
            if (i != (int)old)
                say("player %d didn't answer the claim: out from frame %u too", i + 1, (unsigned)s);
        }
    }
    mig.handed = planned ? 1u << old : 0;
    if (!planned) {
        mig.old_addr = host_addr;
        if (online)
            stand_in(&mig.old_addr, old);
        mig.alone = mig.silent && (in & ~(1u << old)) == 1u << local_port ? 1u << old : 0;
        /* Gone on alone: the server tells the old host online, and on a LAN
         * its game goes on too. */
        mig.old_until_us = mig.alone ? 0 : t + MIG_TELL_US;
        mig.old_told_us = 0;
    }
    for (int f = 0; f < RING; f++)
        own[f] = mine[f];
    own_through = input_through;
    memset(hashes, 0, sizeof(hashes));
    host_port = (unsigned)local_port;
    mode = 1;
    lobby.mode = 1;
    if (!online && lobby.room_known)
        room_set = lobby.room; /* for whoever joins later (online S_PROMOTE's answer does it) */
    mig_reset();
    if (!planned)
        mig.gone |= 1u << old;
    last_send_us = 0;
    if (planned)
        say("this console (player %d) is the host now, term %u, from frame %u; player %u plays on", local_port + 1,
            term, (unsigned)s, old + 1);
    else
        say("this console (player %d) is the host now, term %u: player %u is out from frame %u", local_port + 1, term,
            old + 1, (unsigned)s);
    snprintf(mig.said, sizeof(mig.said), planned ? "You are the host now (better connection)."
                                                 : "The host left. You are the host now.");
    mig.said_until_us = t + MIG_SAY_US;
    promote_begin();
}

/* The new host: a vote from a console the old host had given a first frame
 * (T_LATEGO) still to come when it went. Only the two of them knew it, so it
 * is in no merged frame yet and got no claim. It plays from that frame as it
 * was told; it says its vote again until it hears this console's merged
 * pads. 1 if the packet was such a vote. */
static int mig_newcomer(Buf *in, const NetHeader *h, const struct sockaddr_in *from)
{
    unsigned k = h->peer, what, tt;
    uint32_t ft, j;
    Peer *p;

    if (h->type != T_MIGRATE || h->key != key || mode != 1 || !term || k >= PORTS || (int)k == local_port)
        return 0;
    what = g8(in);
    tt = g8(in);
    g8(in);
    ft = g32(in);
    j = in->left >= 4 ? g32(in) : 0;
    p = &peers[k];
    if (in->bad || what != NETW_MIGRATE_VOTE || tt != term || p->used || ((mig.gone >> k) & 1) ||
        ft > final_through || final_through - ft >= RING / 2 || j <= final_through || j - final_through >= RING / 2)
        return 1;
    memset(p, 0, sizeof(*p));
    p->used = 1;
    p->playing = 1;
    p->chars_done = 1;
    p->rollback = 1;
    p->rollback_window = gdl_net_rollback_window;
    p->addr = *from;
    p->heard_us = p->in_us = now_us();
    p->have_through = j - 1;
    p->acked = ft;
    p->join_frame = j;
    say("player %u was joining when the host went: it plays from frame %u", k + 1, (unsigned)j);
    return 1;
}

/* Whether another player voted that doesn't have this console's first frame
 * yet: it wouldn't take it for its host. */
static int mig_unknown_to(unsigned left)
{
    for (int k = 0; k < PORTS && cu.j; k++)
        if (k != local_port && ((mig.votes & left) >> k & 1) && mig.vote_ft[k] < cu.j)
            return 1;
    return 0;
}

/* In the joiner's frame wait (and rollback's), every pass. */
static void mig_tick(void)
{
    uint64_t t = now_us();
    unsigned left, pending = 0;

    if (!mig_possible())
        return;
    if (!mig.on && t - host_heard_us > (final_through > delay ? MIG_SILENT_US : START_GRACE_US)) {
        mig_start("is silent");
        t = now_us(); /* not before mig.since_us: the waits below count from there */
    }
    if (!mig.on)
        return;
    if (mig.silent)
        online_keepalive(1); /* whether the server still hears this console (mig_alone) */
    /* A console that only just joined: the others may not have its first
     * frame, and then choose without it. */
    if (only_just_in() && t - mig.since_us > AGAIN_MIG_US && again_can(mig.silent ? 2 : 1))
        again_restart(mig.silent ? "is silent" : bye_reason(host_bye));
    left = mig_left();
    /* Votes are said again every MIG_EVERY_US while the host is gone
     * there: one not said lately was withdrawn (the host came back to that
     * console), so it no longer counts toward choosing. */
    if (mig.cand < 0)
        for (int k = 0; k < PORTS; k++)
            if (k != local_port && ((mig.votes >> k) & 1) && t - mig.vote_us[k] > MIG_VOTE_US)
                mig.votes &= ~(1u << k);
    if (t - mig.last_us >= MIG_EVERY_US) {
        mig.last_us = t;
        mig_send_all(mig.cand == local_port ? NETW_MIGRATE_CLAIM : NETW_MIGRATE_VOTE);
    }
    if (mig.cand < 0) {
        int low = -1;
        /* A joiner heard lately that hasn't said the host is gone still
         * hears it: no takeover while it does. */
        for (int k = 0; k < PORTS; k++)
            if (k != local_port && ((left >> k) & 1) && !((mig.votes >> k) & 1) && mig.heard_us[k] &&
                t - mig.heard_us[k] < MIG_SILENT_US)
                pending |= 1u << k;
        if (pending || ((mig.votes & left) != left && t - mig.since_us < MIG_GRACE_US))
            return;
        for (int k = PORTS - 1; k >= 0; k--)
            if ((mig.votes & left & ~mig.skip) >> k & 1)
                low = k;
        if (low == local_port && mig_unknown_to(left)) {
            mig.skip |= 1u << local_port;
            return;
        }
        if (low < 0)
            return;
        mig.cand = low;
        mig.cand_us = t;
        if (low == local_port) {
            mig.acked = 1u << local_port;
            mig.ack_ft[local_port] = final_through;
            mig.last_us = 0;
            say("claiming the host's place (term %u; the last final frame here is %u)", term + 1,
                (unsigned)final_through);
        } else {
            say("player %d is to take the host's place; waiting for its claim", low + 1);
        }
        return;
    }
    if (mig.cand == local_port) {
        unsigned want = mig.votes & left;
        uint32_t top = final_through;
        for (int k = 0; k < PORTS; k++)
            if ((mig.acked >> k) & 1 && mig.ack_ft[k] > top)
                top = mig.ack_ft[k];
        /* Every voter's answer (or the wait over), and every merged frame
         * any of them has. */
        if (((mig.acked & want) != want && t - mig.cand_us < MIG_ACK_WAIT_US) || final_through < top)
            return;
        /* Only the larger part of the players left goes on (on a tie, the
         * part with the lowest-numbered one): a network split in two never
         * makes two games. A part too small waits for the timeout. */
        {
            /* A host that went silent (not one that said goodbye) may be
             * alive on the other side of a split: it counts too, so a
             * one-to-one split never makes two hosts. */
            unsigned all_mask = left | (mig.silent ? 1u << host_port : 0u);
            unsigned have = bits4(mig.acked & left), all = bits4(all_mask), low = all_mask & (0u - all_mask);
            if ((have * 2 < all || (have * 2 == all && !(mig.acked & low))) && !mig_alone(left, t)) {
                if (!mig.small_said) {
                    say("only %u of the %u players%s answered: not enough to go on as the host", have, all,
                        mig.silent ? " (the silent host counted)" : " left");
                    mig.small_said = 1;
                }
                return;
            }
        }
        mig_become_host(0);
        return;
    }
    if (t - mig.cand_us > MIG_SILENT_US) {
        say("player %d didn't take the host's place; choosing again", mig.cand + 1);
        mig.skip |= 1u << mig.cand;
        mig.cand = -1;
        mig.since_us = t;
    }
}

static void mig_become_host(int planned);

static void mig_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from)
{
    int k = (int)h->peer;
    unsigned what, tt, old;
    uint32_t ft;

    (void)from;
    if (mode != 2 || !active || h->key != key || k >= PORTS || k == local_port)
        return;
    what = g8(in);
    tt = g8(in);
    old = g8(in);
    ft = g32(in);
    if (in->bad || tt != term + 1 || old != host_port)
        return;
    mig.heard_us[k] = now_us();
    if (what == NETW_MIGRATE_HANDOFF) {
        unsigned to = g8(in);
        uint32_t acked[PORTS];
        for (int i = 0; i < PORTS; i++)
            acked[i] = g32(in);
        if (in->bad || k != (int)host_port || to >= PORTS)
            return;
        if ((int)to != local_port) {
            /* The others wait for the new host's merged pads (mig_adopt):
             * a planned move, whatever a takeover here thinks. */
            mig.handoff_to = (int)to + 1;
            return;
        }
        if (final_through < ft)
            return; /* the host's merged pads up to it first (they keep coming) */
        say("player %u hands the host's place to this console at frame %u (better connection)", host_port + 1,
            (unsigned)ft + 1);
        memcpy(mig.ack_ft, acked, sizeof(mig.ack_ft));
        mig_become_host(1);
        return;
    }
    if (what == NETW_MIGRATE_VOTE || what == NETW_MIGRATE_CLAIM) {
        mig.votes |= 1u << k;
        mig.vote_us[k] = now_us();
        mig.vote_ft[k] = ft;
    }
    if (what == NETW_MIGRATE_CLAIM) {
        if (!mig.on)
            return; /* the host is still here: no answer */
        if (!((mig_left() >> k) & 1))
            return; /* no player yet, as far as is final here: it can't be the host */
        if (mig.cand < 0 || k <= mig.cand) {
            if (mig.cand != k)
                say("player %d claims the host's place (term %u)", k + 1, tt);
            mig.cand = k;
            mig.cand_us = now_us();
            mig_ack(k, ft + 1);
            mig.answered = 1;
        }
        return;
    }
    if (what == NETW_MIGRATE_ACK && mig.on && mig.cand == local_port) {
        unsigned rt = g8(in);
        uint32_t rf = g32(in), dsf = g32(in), first = g32(in);
        unsigned count = g8(in);
        if (in->bad)
            return;
        /* The takeover waits for the frames an answer names: none is
         * further ahead than the log its sender keeps. */
        if (ft > final_through && ft - final_through >= RING / 2)
            return;
        if (!((mig.acked >> k) & 1))
            say("player %d answered: its last final frame is %u", k + 1, (unsigned)ft);
        mig.acked |= 1u << k;
        mig.ack_ft[k] = ft;
        if (rt > raise_to && rt <= 10) {
            raise_to = rt;
            raise_frame = rf;
        }
        if (dsf != UINT32_MAX && dsf < desync_frame)
            desync_frame = dsf;
        for (unsigned c = 0; c < count; c++) {
            Merged m;
            memset(&m, 0, sizeof(m));
            m.mask = (uint8_t)g8(in);
            for (int i = 0; i < PORTS; i++)
                if (m.mask & (1u << i))
                    gpad(in, &m.pad[i]);
            if (in->bad)
                return;
            take_merged(first + c, &m);
        }
    }
}

/* T_MERGED from a joiner with a newer term: it took the host's place
 * (this console may have missed the claim). It is the host from now on;
 * its ack says which pads it has from this console. */
static void mig_adopt(Buf *in, const NetHeader *h)
{
    Buf peek = *in;
    unsigned k = h->peer, old = host_port, tt;
    uint32_t ack;

    if (mode != 2 || !active || k >= PORTS || (int)k == local_port || !((slot(final_through)->mask >> k) & 1))
        return;
    ack = g32(&peek);
    g32(&peek);
    g8(&peek);
    tt = g8(&peek) >> 4;
    /* A newer term (modulo 16: takeovers come one at a time). */
    if (peek.bad || ((tt - term) & 15u) == 0 || ((tt - term) & 15u) > 8)
        return;
    /* After a handover the old host plays on: where it is, for the next
     * takeover (no roster says where the first host is). */
    if (!online && !mates[old].known) {
        mates[old].addr = host_addr;
        mates[old].known = 1;
    }
    term += (tt - term) & 15u;
    host_port = k;
    if (online)
        stand_in(&host_addr, k);
    else if (mates[k].known)
        host_addr = mates[k].addr;
    host_acked = ack <= input_through ? ack : input_through;
    host_heard_us = now_us();
    host_lost = 0;
    host_bye = 0;
    if (mig.on && mig.handoff_to != (int)k + 1) {
        mig.gone |= 1u << old;
        went((int)old, mig.silent);
        say("player %u is the host now (term %u); player %u is out", k + 1, term, old + 1);
        snprintf(mig.said, sizeof(mig.said), "The host left. Player %u is the host now.", k + 1);
    } else {
        /* Not a takeover this console took part in: the host moved it
         * (Best connection hosts), or this one missed the claim. */
        say("player %u is the host now (term %u)", k + 1, term);
        snprintf(mig.said, sizeof(mig.said), "Player %u is the host now.", k + 1);
    }
    mig_reset();
    seat_recv_new_host();
    mig.said_until_us = now_us() + MIG_SAY_US;
}

/* An old host the others replaced: the session is over here. */
static void host_replaced(int i)
{
    if (i >= 0)
        say("player %d went on with another host: the others replaced this console as the host; the session is over",
            i + 1);
    else
        say("the server moved the room's host to another console; the session is over here");
    /* No LEAVE: another player may have this place by now, and the server,
     * which last heard the place from here, would take that one out. Its
     * next keepalive moves the place back to it. */
    room_state = 0;
    stats_end();
    say_sizes();
    active = 0;
    fflush(stdout);
    if (gdl_net_end_hook)
        gdl_net_end_hook("Connection lost", "The others went on with a new host.");
    to_title(3, NULL);
}

/* Online, a new host: the server moves the room's host here (S_PROMOTE). */
static void promote_begin(void)
{
    if (!online)
        return;
    promote_want = 1;
    promote_tries = 0;
    promote_us = 0;
}

/* Best connection hosts (a room setting, off by default): the host's place
 * moves to the player whose worst round trip to the others is lowest, by
 * BEST_GAIN_US or more, held hand.hold_s seconds of game time (frames at
 * 34 ms, so the same on every machine), at a lockstep frame (a
 * level load: every console waits for the real pads there), at most once a
 * stretch. Round trips: the host pings each joiner once a second in the
 * session; each joiner reports its own to the others in T_INPUT. The host
 * merges nothing past its last final frame and says HANDOFF; the chosen
 * joiner, once it has every merged frame up to there, is the host from the
 * next (mig_become_host, planned: nobody is dropped). Its first T_MERGED
 * turns the old host into a joiner (host_to_joiner) and the others follow
 * it as after a takeover (mig_adopt). Online only to a joiner the host has
 * a direct path to: the server's PROMOTE takes the old host out of the room,
 * so its relayed links end. Not while someone joins, up to their first
 * final frame: the new host wouldn't know them. */
static int late_busy(void);
#define BEST_GAIN_US 20000u
#define SESSION_PING_US 1000000u
static uint32_t peer_p90(const Peer *p);

/* A player's worst round trip to the others (us), UINT32_MAX not known. */
static uint32_t best_worst(int c)
{
    uint32_t w = 0;
    if (c == (int)host_port) {
        for (int i = 0; i < PORTS; i++) {
            uint32_t q;
            if (!peers[i].used || peers[i].dropped)
                continue;
            q = peer_p90(&peers[i]);
            if (q == UINT32_MAX)
                return UINT32_MAX;
            q += hand.test_ms[i] * 1000u;
            if (q > w)
                w = q;
        }
        return w;
    }
    w = peer_p90(&peers[c]);
    if (w == UINT32_MAX || !peers[c].mesh_heard)
        return UINT32_MAX;
    w += hand.test_ms[c] * 1000u; /* its link to this host */
    for (int k = 0; k < PORTS; k++) {
        int ms;
        if (k == c || k == (int)host_port || !peers[k].used || peers[k].dropped)
            continue;
        ms = peers[c].mesh_ms[k];
        if (ms < 0)
            return UINT32_MAX; /* not known, or no direct path */
        if ((uint32_t)ms * 1000u > w)
            w = (uint32_t)ms * 1000u;
    }
    return w;
}

static void best_try(uint32_t n, int lockstep);

static void best_tick(uint32_t n)
{
    uint64_t t = now_us();
    uint32_t mine_w, best_w = UINT32_MAX;
    int best = -1;

    if (!active || !room_set.best_host || gdl_net_rollback_window <= 0 || hand.on)
        return;
    if (gdl_net_run_ahead > 0)
        hand.done_here = 0; /* gameplay again: the next load may move it */
    if (n % 30 == 0) {
        mine_w = best_worst((int)host_port);
        for (int c = 0; c < PORTS; c++) {
            uint32_t w;
            if (c == (int)host_port || !peers[c].used || peers[c].dropped)
                continue;
            if (online && links[c].path != GDL_NET_PATH_DIRECT)
                continue;
            w = best_worst(c);
            if (w < best_w) {
                best_w = w;
                best = c;
            }
        }
        /* The candidate held so far stays while it still gains enough (a
         * near tie with another doesn't start the hold again). */
        if (hand.cand >= 0 && best >= 0 && hand.cand != best) {
            uint32_t w = best_worst(hand.cand);
            if (w != UINT32_MAX && mine_w != UINT32_MAX && mine_w >= w + BEST_GAIN_US) {
                best = hand.cand;
                best_w = w;
            }
        }
        if (best < 0 || mine_w == UINT32_MAX || best_w == UINT32_MAX || mine_w < best_w + BEST_GAIN_US) {
            hand.cand = -1;
        } else if (best != hand.cand) {
            hand.cand = best;
            hand.cand_since = n;
            say("player %d's links are better than this host's (worst round trip %u ms, here %u ms); moving the "
                "host's place there if it stays so for %u s of game time (to frame %u)",
                best + 1, (unsigned)(best_w / 1000), (unsigned)(mine_w / 1000), hand.hold_s,
                (unsigned)(n + (uint32_t)((uint64_t)hand.hold_s * 1000000u / FRAME_US)));
        }
    }
    best_try(n, gdl_net_run_ahead <= 0);
}

/* The handover once the candidate has held long enough, at a lockstep
 * moment: a frame that may not run ahead (a menu), or rollback's barrier
 * (gdl_net_wait_final: a load, where every console waits for the real pads
 * anyway; a level started straight into play has no other). */
static void best_try(uint32_t n, int lockstep)
{
    /* Not while a player is joining mid-game: only this host knows of it. */
    if (!active || !room_set.best_host || hand.on || hand.cand < 0 || hand.done_here || !lockstep || late_busy() ||
        (int32_t)(n - hand.cand_since) < (int32_t)((uint64_t)hand.hold_s * 1000000u / FRAME_US))
        return;
    hand.on = 1;
    hand.to = hand.cand;
    hand.ft = final_through;
    hand.sent_us = 0;
    hand.done_here = 1;
    hand.cand = -1;
    for (int i = 0; i < PORTS; i++)
        hand.acked[i] = i == (int)host_port ? final_through : peers[i].used ? peers[i].acked : 0;
    say("frame %u: handing the host's place to player %d from frame %u (better connection)", (unsigned)n, hand.to + 1,
        (unsigned)hand.ft + 1);
}

/* The handover, every pass of the old host's frame until the new host's
 * first merged pads come: HANDOFF to everyone every 50 ms. */
static void best_send(void)
{
    uint64_t t = now_us();
    if (!hand.on || t - hand.sent_us < 50000u)
        return;
    hand.sent_us = t;
    for (int i = 0; i < PORTS; i++) {
        Buf o;
        if (!peers[i].used || peers[i].dropped)
            continue;
        mig_head(&o, NETW_MIGRATE_HANDOFF);
        /* The head's last final frame is the handover's. */
        o.b[o.n - 4] = (unsigned char)hand.ft;
        o.b[o.n - 3] = (unsigned char)(hand.ft >> 8);
        o.b[o.n - 2] = (unsigned char)(hand.ft >> 16);
        o.b[o.n - 1] = (unsigned char)(hand.ft >> 24);
        p8(&o, (unsigned)hand.to);
        for (int k = 0; k < PORTS; k++)
            p32(&o, hand.acked[k]);
        send_to(&peers[i].addr, &o);
    }
}

/* The old host, once the new one's first merged pads came: a joiner from
 * now on, its own pads (own) as a joiner's (mine), the others as mesh
 * peers. The packet is then read as a joiner reads one. */
static void host_to_joiner(int i, Buf *in)
{
    Buf peek = *in;
    uint32_t ack = g32(&peek);
    unsigned old = host_port;

    for (int f = 0; f < RING; f++)
        mine[f] = own[f];
    input_through = own_through;
    host_acked = ack <= input_through ? ack : input_through;
    host_addr = peers[i].addr;
    host_heard_us = now_us();
    host_lost = 0;
    host_bye = 0;
    for (int k = 0; k < PORTS; k++) {
        Mate *m = &mates[k];
        if (k == i || k == (int)old || !peers[k].used || peers[k].dropped)
            continue;
        if (!online) {
            m->addr = peers[k].addr;
            m->known = 1;
        }
        memset(m->in_frame, 0, sizeof(m->in_frame));
        m->have_through = m->acked = final_through;
        m->newest = 0;
        m->rtt_ms = -1;
    }
    local_port = (int)old;
    host_port = (unsigned)i;
    term++;
    mode = 2;
    lobby.mode = 2;
    hand.on = 0;
    hand.to = -1;
    mig_reset();
    say("player %d is the host now (term %u, better connection); this console plays on as player %u", i + 1, term,
        old + 1);
    snprintf(mig.said, sizeof(mig.said), "Player %d is the host now (better connection).", i + 1);
    mig.said_until_us = now_us() + MIG_SAY_US;
}

/* The host, in a session with Best connection hosts: a ping to each joiner
 * once a second, for the round trips above. */
static void best_ping(void)
{
    uint64_t t = now_us();
    if (!room_set.best_host)
        return;
    for (int i = 0; i < PORTS; i++) {
        Peer *p = &peers[i];
        Buf o;
        if (!p->used || p->dropped || t - p->last_ping < SESSION_PING_US)
            continue;
        p->last_ping = t;
        header(&o, T_PING);
        p32(&o, ++p->ping_seq);
        p->ping_sent[p->ping_seq % 64] = t;
        p->ping_back[p->ping_seq % 64] = 0;
        p64(&o, t);
        p16(&o, 0xFFFFu);
        p8(&o, delay);
        send_to(&p->addr, &o);
    }
}

/* The new host's own duties after a takeover, every pass of its frame. */
static void mig_host_tick(void)
{
    uint64_t t = now_us();

    best_send();
    best_ping();

    if (mig.old_until_us && t < mig.old_until_us && t - mig.old_told_us >= 1000000u) {
        /* The old host may come back (a long cut): it hears it was replaced. */
        Buf o;
        if (!mig.old_told_us)
            say("telling the old host (at %s) it was replaced, once a second for %u s", addr_str(&mig.old_addr),
                (unsigned)(MIG_TELL_US / 1000000u));
        mig.old_told_us = t;
        header(&o, T_BYE);
        p8(&o, NETW_BYE_DROPPED);
        send_to(&mig.old_addr, &o);
    }
    if (online && active && server_forgot && srv_ver >= 2)
        host_replaced(-1);
    if (!promote_want || !online || room_state != 1 || t - promote_us < 500000u)
        return;
    if (srv_ver < 2) {
        say("the server speaks control version 1: it can't move the room's host; links through it end");
        promote_want = 0;
        room_echo = 1; /* not this console's room: nothing to say about it */
        return;
    }
    if (++promote_tries > 20) {
        say("the server didn't answer the move of the room's host");
        promote_want = 0;
        room_echo = 1;
        return;
    }
    promote_us = t;
    {
        unsigned char b[11];
        b[0] = (unsigned char)room_handle;
        b[1] = (unsigned char)(room_handle >> 8);
        b[2] = (unsigned char)room_peer;
        for (int i = 0; i < 8; i++)
            b[3 + i] = (unsigned char)(room_key >> (8 * i));
        server_send(S_PROMOTE, b, sizeof(b), 32);
    }
}

static void join_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from)
{
    if (h->type == T_PEERPADS) {
        mesh_packet(in, h, from);
        return;
    }
    if (h->type == T_MIGRATE) {
        mig_packet(in, h, from);
        return;
    }
    if (h->type == T_CHAT) {
        chat_heard(h, in);
        return;
    }
    if (h->type == T_MERGED && h->key == key && h->peer != host_port)
        mig_adopt(in, h);
    /* The host is known by its port (0, or a takeover's) and the key; it
     * may move too (on a LAN not to the first host's address after a
     * takeover: a test proxy forwards the others' packets from it). */
    if (h->key != key || h->peer != host_port)
        return;
    if (!same_addr(from, &host_addr) && !(term && !online && same_addr(from, &first_host_addr))) {
        say("the host now sends from %s (was %s)", addr_str(from), addr_str(&host_addr));
        host_addr = *from;
    }
    host_heard_us = now_us();
    if (copy_join_packet(in, h))
        return;
    /* The host heard again before anyone took its place: a false alarm (a
     * slow start, a short cut). The takeover is called off here, so a later
     * one (or a handover) finds every player still in. Also this console's
     * own claim, short of answers (it would be the host by now otherwise);
     * one that answered it gives up on it after MIG_SILENT_US and then
     * hears the host too. Another's claim this one answered stands. */
    if (mig.on && mig.silent && (mig.cand < 0 || mig.cand == local_port)) {
        say("the host is back (player %u): no new host after all", host_port + 1);
        mig_reset();
    }
    if (host_lost) {
        host_lost = 0;
        link_back((int)host_port);
        say("the host is back%s",
            !online ? "" : links[host_port].path == GDL_NET_PATH_DIRECT ? " (direct)" : " (through the server)");
    }
    if (h->type == T_SEATRECS) {
        seat_recv(in);
        return;
    }
    if (h->type == T_BYE) {
        unsigned why = g8(in);
        if (in->bad || !why)
            why = NETW_BYE_HOST_ENDED;
        if (!host_bye)
            say("the host left: %s", bye_reason(why));
        host_bye = why;
        /* The host ending a desynced session stops here at the agreed
         * frame (or, if its last pads are lost, when they don't come). */
        if ((why == NETW_BYE_HOST_ENDED || why == NETW_BYE_LOBBY || why == NETW_BYE_HANDOVER) && mig_possible()) {
            /* The host left: the players left go on with a new one. */
            mig_start(why == NETW_BYE_HANDOVER ? "handed the game over" : "left");
        } else if (why == NETW_BYE_REMOVED) {
            join_end(0, "You were removed by the host", "The host took this console out of the game.");
        } else if (why == NETW_BYE_DROPPED) {
            join_end(3, "Connection lost", "The host stopped hearing from this console and went on without it.");
        } else if (why == NETW_BYE_REGROUP) {
            regroup("the host regroups");
        } else if (why == NETW_BYE_LOBBY) {
            static char line[160];
            if (online)
                snprintf(line, sizeof(line),
                         "The host is back in its lobby: choose Join online (room %s is filled in) to play again.",
                         room_code);
            else
                snprintf(line, sizeof(line), "The host is back in its lobby: choose Join a LAN game to play again.");
            join_end(0, "The host ended the game", line);
        } else if (why != NETW_BYE_DESYNC)
            join_end(0, "The host ended the game", "The session is over on every console.");
        return;
    }
    if (h->type == T_PING) {
        /* In a session too, once a second (Best connection hosts): back
         * at once, as in the lobby. */
        Buf o;
        uint32_t seq = g32(in);
        uint64_t sent = g64(in);
        if (in->bad)
            return;
        header(&o, T_PONG);
        p32(&o, seq);
        p64(&o, sent);
        p32(&o, hold_us > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)hold_us);
        send_to(&host_addr, &o);
        return;
    }
    if (h->type != T_MERGED)
        return;
    {
        uint32_t ack = g32(in), dsf = g32(in);
        int lead = (int)(signed char)(unsigned char)g8(in);
        unsigned rt = g8(in), tt = rt >> 4;
        int rel = (int16_t)(uint16_t)g16(in);
        uint32_t first = g32(in);
        unsigned count = g8(in);
        rt &= 15u;
        if (in->bad || tt != (term & 15u))
            return;
        /* This console told a claimant its last final frame, and that one
         * is the host from the next. The old host, back just now, may have
         * merged more with its own pads in: taken here, this console would
         * play those frames with other pads than the rest. A claim not said
         * again for a second was called off (the claimant heard the host
         * too): then the host is heard as before. */
        if (mig.on && mig.answered && now_us() - mig.cand_us < MIG_VOTE_US)
            return;
        host_lead = lead;
        if (rt > delay && rt <= 10) {
            raise_frame = (uint32_t)((int64_t)first + rel);
            raise_to = rt;
        }
        if (ack > host_acked && ack <= input_through)
            host_acked = ack;
        if (dsf != UINT32_MAX && !desync_told) {
            desync_told = 1;
            desync_frame = dsf;
            say("DESYNC at frame %u: the host says this console's game differs", (unsigned)dsf);
        }
        for (unsigned k = 0; k < count; k++) {
            Merged m;
            uint32_t f = first + k;
            memset(&m, 0, sizeof(m));
            m.mask = (uint8_t)g8(in);
            for (int i = 0; i < PORTS; i++)
                if (m.mask & (1u << i))
                    gpad(in, &m.pad[i]);
            if (in->bad)
                return;
            take_merged(f, &m);
        }
        if (in->left >= 5) {
            unsigned ask = g8(in);
            uint32_t from = g32(in);
            if (!in->bad && ask && ask != rs_seen && !gdl_net_resync_want) {
                rs_seen = ask;
                gdl_net_resync_from = from;
                gdl_net_resync_want = 1;
                say("the host says this console's game differs: resyncing from frame %u", (unsigned)from);
            }
        }
        if (in->left >= NETW_MERGED_COPY_BYTES) {
            unsigned serial = g8(in);
            uint32_t at = g32(in);
            unsigned targets = g8(in);
            if (!in->bad && serial)
                copy_heard(serial, at, targets);
        }
    }
}

static void join_recv_all(void)
{
    Buf in;
    NetHeader h;
    struct sockaddr_in from;
    int r;
    for (int k = 0; k < READ_MAX && (r = recv_one(&in, &h, &from, 0)) != 0; k++)
        if (r == 1)
            join_packet(&in, &h, &from);
}

/* The light time sync: the hold per frame is FRAME_US + sync_us, with
 * sync_us from -2 to +2 ms, moved every HASH_EVERY frames so that this
 * console's pads reach the host about as far ahead of need as the host's
 * merged pads reach it. A joiner the host keeps waiting for runs its next
 * frames a little shorter; one whose pads are always early, a little
 * longer. Frames, game time and the pads are untouched. */
static void join_sync(uint32_t n)
{
    int here = (int)((int64_t)final_through - (int64_t)n);
    int32_t d;

    if (here < -64)
        here = -64;
    if (here > 64)
        here = 64;
    avg_there += (host_lead * 256 - avg_there) / 16;
    avg_here += (here * 256 - avg_here) / 16;
    if (!pace || !sync_on || n % HASH_EVERY != 0 || n < 4 * HASH_EVERY)
        return;
    d = (avg_there - avg_here) / 2;
    sync_us = d < -384 ? -2000 : d < -128 ? -1000 : d > 384 ? 2000 : d > 128 ? 1000 : 0;
    if (sync_us != sync_said && n % 300 == 0) {
        say("time sync: %d us a frame (ahead of need: at the host %.1f frames, here %.1f)", 34000 + sync_us,
            avg_there / 256.0, avg_here / 256.0);
        sync_said = sync_us;
    }
}

/* A joiner's, the same: the host gone quiet. */
static void join_lost_check(uint32_t n, uint64_t t)
{
    /* Until the host's first frame comes, it may still be loading:
     * not lost yet (the timeout still holds). */
    if (!host_lost && t - host_heard_us > (final_through > delay ? LOST_US : START_GRACE_US)) {
        host_lost = 1;
        say("nothing heard from the host for %u s at frame %u; the link is lost (the session ends after %u s)",
            (unsigned)(LOST_US / 1000000u), (unsigned)n, (unsigned)(timeout_us / 1000000u));
    }
    if (host_lost && !mig.on)
        online_reintro((int)host_port);
    if (t - host_heard_us > timeout_us) {
        char line[96];
        if (only_just_in() && again_can(1))
            again_restart("is silent");
        snprintf(line, sizeof(line), "Nothing came from the host for %u seconds.",
                 (unsigned)(timeout_us / 1000000u));
        join_end(3, "Connection lost", line);
    }
}

/* Who a joiner's frame waits for (net_who.h). A host that is heard, has
 * this console's pads for the frame and still made none final for a while
 * stands in its own frame's wait, for another player: while it waits it
 * sends every few ms (host_send_paced), and while it loads or is slow it
 * doesn't, or makes frames final. With nobody in who could be late, that is
 * for a player on the way in, whose first pads everyone waits for. */
static void join_waits_for(char *out, size_t n, uint64_t t)
{
    unsigned in = slot(final_through)->mask & ~(1u << local_port) & ~(1u << host_port), late = 0, told = 0;
    int host_ok = !mig.on && !host_lost && t - host_heard_us < STALL_US && t - final_us >= STALL_US &&
                  host_acked > final_through;

    for (int k = 0; k < PORTS; k++)
        if (mesh_with(k) && mig.heard_us[k] && mig.heard_us[k] + NETWHO_DIRECT_US >= final_us) {
            told |= 1u << k;
            if (mates[k].have_through <= final_through)
                late |= 1u << k;
        }
    if (coming && !late) {
        if (!(in & ~told))
            late = coming;
        in |= coming;
    }
    netwho_waiting(out, n, host_ok, in, late);
}

/* A joiner's notice, waiting for who. */
static void join_notice(uint64_t waited, const char *who)
{
    char shown[48], line[96];

    line[0] = 0;
    snprintf(shown, sizeof(shown), "Waiting for %s", who);
    if (host_lost)
        snprintf(line, sizeof(line), "The connection was lost; the game ends after %u s.",
                 (unsigned)(timeout_us / 1000000u));
    if (mig.on && mig.silent && mig_left() == 1u << local_port) {
        /* Nobody to choose from: the host may still come back (mig_alone). */
        if (!online || now_us() - keep_echo_us < KEEP_RUN_US)
            snprintf(line, sizeof(line), "The connection was lost; it drops out after %u s.",
                     (unsigned)(timeout_us / 1000000u));
        notice(waited, "Waiting for the host", line);
        return;
    }
    if (mig.on)
        snprintf(line, sizeof(line), "Choosing a new host among the players left.");
    notice(waited, mig.on ? "The host left" : shown, line);
}

static void join_frame(uint32_t n)
{
    uint64_t waited_from = 0, told = 0, t_in = now_us(), have = 0;

    /* A frame run again after a rollback's jump back (src/game/rollback.c)
     * already read and sent its pad: the same pad stays. */
    if ((int32_t)(n + delay - input_through) > 0 || !gdl_net_rollback_window) {
        raise_apply(n, mine);
        local_pad(&mine[(n + delay) & (RING - 1)]);
        input_through = n + delay;
    }
    if (n % HASH_EVERY == 0 && gdl_net_hash && (!gdl_net_rollback_window || n >= 2 * HASH_EVERY)) {
        uint32_t hf = gdl_net_rollback_window && gdl_net_hash_at ? n - HASH_EVERY : n;
        pend_hash_frame = hf;
        pend_hash = hf != n ? gdl_net_hash_at(hf) : gdl_net_hash();
    }
    join_send_paced(1, now_us());
    mesh_send_all();
    join_recv_all();
    join_sync(n);
    for (;;) {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t;

        join_recv_all();
        online_keepalive(host_lost);
        punch_tick();
        mig_tick();
        if (mode == 1)
            return; /* this console took the host's place: gdl_net_frame goes on as the host */
        t = now_us();
        mid_frame(t, 0);
        join_send_paced(t - last_send_us >= 8000u, t);
        join_lost_check(n, t);
        if (final_through + (uint32_t)gdl_net_run_ahead >= n && !have)
            have = t;
        if (final_through + (uint32_t)gdl_net_run_ahead >= n && t >= deadline_us) {
            frame_stats(n, t_in, have, t, host_lead, (int)((int64_t)final_through - (int64_t)n));
            break;
        }
        if (final_through < n) {
            char who[32];
            join_waits_for(who, sizeof(who), t);
            if (!waited_from)
                waited_from = t;
            else if (t - waited_from > 1000000u && t - told > 2000000u) {
                say("frame %u: waiting for %s", (unsigned)n, who);
                told = t;
            }
            if (host_bye == NETW_BYE_DESYNC && t - waited_from > 1000000u) {
                /* The host stopped on a desync and its last pads didn't
                 * come: stop here too. */
                desync_frame = desync_frame == UINT32_MAX ? n : desync_frame;
                host_gone_stop = 1;
                return;
            }
            join_notice(t - waited_from, who);
            if (t - waited_from > 100000u)
                pump_events();
        }
        {
            uint64_t wait = final_through + (uint32_t)gdl_net_run_ahead >= n ? deadline_us - t : 2000u;
            if (wait > 2000u)
                wait = 2000u;
            wait = mid_frame(t, wait);
            if (recv_one(&in, &h, &from, wait ? wait : 1) == 1)
                join_packet(&in, &h, &from);
        }
    }
}

#define DESYNC_GRACE 90u

/* The session's inputs at the end of a desync's dump (docs/netplay.md, "A
 * desync report"): its log from frame 0, which runs past the split by
 * DESYNC_GRACE frames by now. Once a desync, at most INPUTS_MAX_WRITES a
 * session, timed: it is the frame's end, so play waits for it. */
#define INPUTS_MAX_WRITES 3
static void desync_inputs(const char *path)
{
    char said[1400];
    uint64_t t0 = now_us();
    unsigned char *b = NULL;
    size_t n = 0;

    if (!gdl_net_inputs || inputs_written >= INPUTS_MAX_WRITES)
        return;
    inputs_written++;
    if (log_on && !cu.on)
        b = netlog_file_bytes(&sess_log, &n);
    if (gdl_net_inputs(path, b, n, sess_log.first, sess_log.next ? sess_log.next - 1 : 0,
                       cu.on ? "a console catching up keeps no log of its own"
                             : log_off_why ? log_off_why : !log_on ? "no session log" : "out of memory",
                       said, sizeof said) == 0)
        say("%s (%.1f ms)", said, (now_us() - t0) / 1000.0);
    else
        say("can't add the session's inputs to %s", path);
    free(b);
}

/* Every hashed field and the session's inputs, as desync-<n>-<host|join>.txt
 * (once a frame). A split the live copy or a regroup mends writes it too,
 * before the host's game replaces this one's: at most INPUTS_MAX_WRITES a
 * session unless the session ends on it (last). */
static uint32_t dumped_at = UINT32_MAX;
static unsigned dumps_written;
static void desync_write(uint32_t n, int last, char *path, size_t pathsz)
{
    path[0] = 0;
    if (!gdl_net_dump || dumped_at == n || (!last && dumps_written >= INPUTS_MAX_WRITES))
        return;
    dumped_at = n;
    dumps_written++;
    log_finals();
    snprintf(path, pathsz, "%s/desync-%u-%s.txt", report_dir[0] ? report_dir : ".", (unsigned)n,
             mode == 1 ? "host" : "join");
    gdl_net_dump(path, n);
    say("the game state at frame %u is in %s; compare it with the other console's", (unsigned)n, path);
    desync_inputs(path);
}

static void desync_stop_now(uint32_t n)
{
    char path[1200];

    desync_write(n, 1, path, sizeof path);
    if (!desync_stop)
        return;
    say("the games came apart at frame %u (GDL_NET_DESYNC=stop); the session is over", (unsigned)desync_frame);
    stats_end();
    fflush(stdout);
    send_bye(NETW_BYE_DESYNC);
    if (gdl_net_desync_hook)
        gdl_net_desync_hook(desync_frame, path); /* the screen, until the player leaves */
    active = 0;
    exit(4);
}

/* The live copy (docs/rollback.md, "Live copy") ------------------------------
 *
 * A resync puts a console's game back to a checkpoint of its own. When
 * that can't mend it (no checkpoint, or the game still differs after), the
 * host puts its own game into that console instead:
 *
 * - The host picks a frame no console can have run past yet (its own
 *   frame, the delay, the window and COPY_MARGIN on top) and names it in
 *   every T_MERGED until the copy ends: the copy point. A console can't run
 *   past the final frames, and the frames past the point only come with it.
 * - Every console stops at that frame's end once its pads are final and
 *   the frames up to it ran on them (rollback.c, copy_settle), and pumps
 *   the network until the host ends the copy.
 * - The console copied to makes its canonical image (src/game/canon.c)
 *   and sends its digest (T_PAGEHASH): each global's name and the hash of
 *   its bytes, and the hash of each 4 KB page of the pool and the host
 *   blocks. The host makes its own image and answers with what the other
 *   lacks (T_PAGES, gdl_canon_delta): the globals that differ, by name, and
 *   for each page of its pool one of the other's with the same hash or the
 *   page itself. Two builds (pc64 and Linux) name the same globals, so a
 *   copy between them sends only the ones that really differ; a dead static
 *   only one build kept is left out. Both go in NETW_CHUNK chunks,
 *   acknowledged (T_PAGEACK).
 * - The console copied to builds the host's image, checks its hash, puts it
 *   in (gdl_canon_restore; rollback.c drops its slots and checkpoints and
 *   saves the new state) and says so (T_COPYDONE, with the hash of its new
 *   image). The host ends the copy (T_COPYDONE RESUME) and every console
 *   plays on from the copy point. The copied console's next state hashes
 *   decide, as after a resync.
 * - A copy that fails or doesn't end within COPY_TIMEOUT_US, a console that
 *   heard of it too late, or a fourth copy within COPY_SPAN frames: every
 *   console regroups (NETW_BYE_REGROUP). The host goes back to its lobby
 *   with the room kept, each joiner joins it again by itself, and nothing
 *   is saved: everyone keeps their own last save. */
#define COPY_MAX 3                   /* copies within ... */
#define COPY_SPAN 18000u             /* ... these frames (10 minutes) before a regroup instead */
#define COPY_MARGIN 45u              /* frames on top of the host's frame, the delay and the window */
#define COPY_TIMEOUT_US 60000000ull  /* the host's copy point, at most */

typedef struct {
    unsigned char *b;
    uint32_t len, n, next; /* bytes, chunks, the first chunk not acknowledged */
    uint64_t *sent;        /* when each chunk last went */
    uint64_t last_us;      /* the last chunk sent (a relayed link's pace) */
} CopyOut;

typedef struct {
    unsigned char *b;
    uint32_t len, n, next; /* bytes, chunks, the first chunk missing */
    uint8_t *have;
    int known;             /* a chunk came: len and n are set */
    uint64_t ack_us;
} CopyIn;

static struct {
    CopyIn hashes; /* the host: a copied console's page hashes */
    CopyOut pages; /* ... what it sends back */
    int result;    /* NETW_COPY_OK or _FAILED, once said */
    uint64_t hash;   /* the image hash it said */
    uint64_t expect; /* the one it should say (canon.c, gdl_canon_delta) */
} cph[PORTS];
static CopyOut cp_out; /* a copied console: its page hashes */
static CopyIn cp_in;   /* ... the host's pages */

static void copy_out_free(CopyOut *o)
{
    free(o->b);
    free(o->sent);
    memset(o, 0, sizeof(*o));
}

static void copy_in_free(CopyIn *c)
{
    free(c->b);
    free(c->have);
    memset(c, 0, sizeof(*c));
}

static void copy_out_set(CopyOut *o, unsigned char *b, uint32_t len)
{
    copy_out_free(o);
    o->b = b;
    o->len = len;
    o->n = (len + NETW_CHUNK - 1) / NETW_CHUNK;
    o->sent = (uint64_t *)calloc(o->n ? o->n : 1, sizeof(uint64_t));
}

/* The chunks due: up to a window past the first not acknowledged, each
 * again after a while; through the server one every 10 ms (its packet
 * rate per address). */
static void copy_send(CopyOut *o, int type, const struct sockaddr_in *to, int relayed, uint64_t t)
{
    uint32_t end = o->next + (relayed ? 8u : 64u);
    int budget = relayed ? 1 : 32;

    if (!o->b || (relayed && t - o->last_us < 10000u))
        return;
    if (end > o->n)
        end = o->n;
    for (uint32_t k = o->next; k < end && budget > 0; k++) {
        Buf b;
        uint32_t at = k * NETW_CHUNK, l = o->len - at < NETW_CHUNK ? o->len - at : NETW_CHUNK;
        if (o->sent[k] && t - o->sent[k] < (relayed ? 300000u : 60000u))
            continue;
        header(&b, type);
        p8(&b, cp.serial);
        p32(&b, o->len);
        p32(&b, k);
        pbytes(&b, o->b + at, l);
        send_to(to, &b);
        o->sent[k] = t;
        o->last_us = t;
        budget--;
    }
}

static void copy_ack(CopyOut *o, Buf *in, int type)
{
    unsigned serial = g8(in), what = g8(in);
    uint32_t next = g32(in);
    if (!in->bad && serial == cp.serial && (int)what == type && next > o->next && next <= o->n)
        o->next = next;
}

/* The longest digest a joiner sends (a game's is under 200 KB) and delta a
 * host does (at most its whole image). */
#define COPY_DIGEST_MAX (16u << 20)
#define COPY_DELTA_MAX (256u << 20)

/* A chunk in, acknowledged; 1 once the whole stream is here. */
static int copy_take(CopyIn *c, Buf *in, int type, const struct sockaddr_in *to)
{
    uint32_t len = g32(in), k = g32(in), at, l;
    uint64_t t = now_us();

    if (in->bad || len > (type == T_PAGEHASH ? COPY_DIGEST_MAX : COPY_DELTA_MAX))
        return 0;
    if (!c->known) {
        c->len = len;
        c->n = (len + NETW_CHUNK - 1) / NETW_CHUNK;
        c->b = (unsigned char *)malloc(len ? len : 1);
        c->have = (uint8_t *)calloc(c->n ? c->n : 1, 1);
        c->known = 1;
        if (!c->b || !c->have) {
            copy_in_free(c);
            return 0;
        }
    }
    if (len != c->len || k >= c->n)
        return 0;
    at = k * NETW_CHUNK;
    l = len - at < NETW_CHUNK ? len - at : NETW_CHUNK;
    if (in->left < l)
        return 0;
    if (!c->have[k]) {
        memcpy(c->b + at, in->r, l);
        c->have[k] = 1;
        while (c->next < c->n && c->have[c->next])
            c->next++;
    }
    if (c->next == c->n || t - c->ack_us >= 15000u) {
        Buf o;
        header(&o, T_PAGEACK);
        p8(&o, cp.serial);
        p8(&o, (unsigned)type);
        p32(&o, c->next);
        send_to(to, &o);
        c->ack_us = t;
    }
    return c->next == c->n;
}

static void copy_done_send(const struct sockaddr_in *to, unsigned serial, unsigned what, uint64_t hash)
{
    Buf o;
    header(&o, T_COPYDONE);
    p8(&o, serial);
    p8(&o, what);
    p64(&o, hash);
    send_to(to, &o);
}

static void copy_note(uint64_t t, const char *line)
{
    static uint64_t last;
    if (gdl_net_notice_hook && t - last >= 100000u) {
        last = t;
        gdl_net_notice_hook("Putting the games back together", line);
    }
}

/* The host: a console's game differs and a resync didn't mend it. 1 when
 * that's taken care of (a copy, or a regroup), 0 to end the session as
 * before (no copy in this session). */
static int copy_wanted(int port, uint32_t frame)
{
    uint32_t n = (uint32_t)gdl_clock_frame();
    unsigned recent = 0;
    Peer *p;

    if (!copy_on || !gdl_net_image || !gdl_net_image_put || !gdl_net_image_hash || !gdl_net_image_digest ||
        !gdl_net_image_delta || !gdl_net_image_apply || gdl_net_rollback_window <= 0 ||
        port < 0 || port == (int)host_port || port >= PORTS || cu.on || mig.on || hand.on)
        return 0;
    p = &peers[port];
    if (cp.open) {
        /* A copy already coming: this one too, while its point is far
         * enough ahead; else the hashes after it decide. */
        if (!(cp.targets & (1u << port)) && n + delay + (uint32_t)gdl_net_rollback_window + 5u < cp.at) {
            cp.targets |= 1u << port;
            say("DESYNC at frame %u: player %d's game differs too; the copy at frame %u goes to it as well",
                (unsigned)frame, port + 1, (unsigned)cp.at);
        }
        if (cp.targets & (1u << port)) {
            p->rs_state = RS_DONE;
            p->rs_from = p->rs_after = cp.at;
            p->rs_deadline = cp.at + RESYNC_WAIT;
        }
        return 1;
    }
    for (int k = 0; k < COPY_MAX; k++)
        recent += cp.done[k] && n - cp.done[k] < COPY_SPAN;
    if (recent >= COPY_MAX) {
        say("DESYNC at frame %u: player %d's game differs again after %u copies in ten minutes", (unsigned)frame,
            port + 1, recent);
        regroup("the games keep coming apart");
        return 1;
    }
    cp.serial = cp.serial % 255u + 1u;
    cp.at = n + delay + (uint32_t)gdl_net_rollback_window + COPY_MARGIN;
    cp.targets = 1u << port;
    cp.open = 1;
    for (int i = 0; i < PORTS; i++) {
        copy_in_free(&cph[i].hashes);
        copy_out_free(&cph[i].pages);
        cph[i].result = 0;
    }
    p->rs_state = RS_DONE;
    p->rs_from = p->rs_after = cp.at;
    p->rs_deadline = cp.at + RESYNC_WAIT;
    gdl_net_copy_at = cp.at;
    say("DESYNC at frame %u: player %d's game differs and a resync didn't mend it: the host copies its game to it "
        "at frame %u", (unsigned)frame, port + 1, (unsigned)cp.at);
    return 1;
}

/* A joiner: T_MERGED names a copy point. */
static void copy_heard(unsigned serial, uint32_t at, unsigned targets)
{
    uint32_t n = (uint32_t)gdl_clock_frame();

    if (serial == cp.seen) {
        /* The host may add consoles to a copy it has named already
         * (copy_wanted). Every T_MERGED names them all, and the one with
         * the copy point's pads was made after the last was added. */
        if (targets & ~cp.targets & (1u << local_port))
            say("the host copies its game to this console too at frame %u", (unsigned)at);
        cp.targets |= targets;
        return;
    }
    cp.seen = cp.serial = serial;
    cp.at = at;
    cp.targets = targets;
    cp.resumed = 0;
    copy_in_free(&cp_in);
    copy_out_free(&cp_out);
    if (n > at) {
        say("the host copies its game at frame %u, but this console is at %u already", (unsigned)at, (unsigned)n);
        for (int r = 0; r < 3; r++)
            copy_done_send(&host_addr, serial, NETW_COPY_LATE, 0);
        return;
    }
    gdl_net_copy_at = at;
    say("the host copies its game %s at frame %u", targets & (1u << local_port) ? "to this console" : "to another",
        (unsigned)at);
}

/* The host's side of the copy's packets from joiner i; 1 when it was one. */
static int copy_host_packet(int i, Buf *in, const NetHeader *h)
{
    if (h->type == T_PAGEHASH) {
        unsigned serial = g8(in);
        if (!in->bad && cp.open && serial == cp.serial && (cp.targets & (1u << i)))
            copy_take(&cph[i].hashes, in, T_PAGEHASH, &peers[i].addr);
        return 1;
    }
    if (h->type == T_PAGEACK) {
        copy_ack(&cph[i].pages, in, T_PAGES);
        return 1;
    }
    if (h->type == T_COPYDONE) {
        unsigned serial = g8(in), what = g8(in);
        uint64_t hash = g64(in);
        if (in->bad)
            return 1;
        if (cp.open && serial == cp.serial && what == NETW_COPY_LATE) {
            say("player %d heard of the copy at frame %u too late", i + 1, (unsigned)cp.at);
            regroup("a console heard of the copy too late");
        }
        if (cp.open && serial == cp.serial && (cp.targets & (1u << i)) && !cph[i].result &&
            (what == NETW_COPY_OK || what == NETW_COPY_FAILED)) {
            cph[i].result = (int)what;
            cph[i].hash = hash;
        }
        if (!cp.open && serial == cp.ended)
            copy_done_send(&peers[i].addr, serial, NETW_COPY_RESUME, 0); /* it missed the end */
        return 1;
    }
    return 0;
}

/* A joiner's side of them, from the host; 1 when it was one. */
static int copy_join_packet(Buf *in, const NetHeader *h)
{
    if (h->type == T_PAGES) {
        unsigned serial = g8(in);
        if (!in->bad && serial == cp.seen && (cp.targets & (1u << local_port)))
            copy_take(&cp_in, in, T_PAGES, &host_addr);
        return 1;
    }
    if (h->type == T_PAGEACK) {
        copy_ack(&cp_out, in, T_PAGEHASH);
        return 1;
    }
    if (h->type == T_COPYDONE) {
        unsigned serial = g8(in), what = g8(in);
        if (!in->bad && serial == cp.seen && what == NETW_COPY_RESUME)
            cp.resumed = 1;
        return 1;
    }
    return 0;
}

/* The host: what joiner i lacks to make the host's image from its own
 * (canon.c's delta of the host's image against the joiner's digest). */
static void copy_build(int i, const unsigned char *img, uint32_t len)
{
    unsigned char *d = NULL;
    size_t n = gdl_net_image_delta(img, len, cph[i].hashes.b, cph[i].hashes.len, &d, &cph[i].expect);

    if (!n || n > 0xFFFFFFFFu) {
        free(d);
        d = NULL;
        n = 0;
        cph[i].result = NETW_COPY_FAILED;
        say("player %d: its image's digest doesn't fit the host's image", i + 1);
        return;
    }
    copy_out_set(&cph[i].pages, d, (uint32_t)n);
    say("player %d: %u KB of the host's %u KB image to send", i + 1, (unsigned)(n / 1024), (unsigned)(len / 1024));
}

static void copy_host(uint32_t f, int settled)
{
    unsigned char *img = NULL;
    size_t len = settled ? gdl_net_image(f, &img) : 0;
    uint64_t hash = len ? gdl_net_image_hash(img, len) : 0, t0 = now_us(), merged_us = 0;
    unsigned left = cp.targets;
    int ok = len != 0;
    char line[96];

    if (!settled)
        say("frame %u: the copy point, but the pads up to it didn't all come", (unsigned)f);
    else if (!len)
        say("frame %u: the copy point, but this build can't make an image of its game (no gdl.canon?)", (unsigned)f);
    else
        say("frame %u: the copy point; the host's game is a %u KB image (%016llX)", (unsigned)f,
            (unsigned)(len / 1024), (unsigned long long)hash);
    snprintf(line, sizeof(line), "The host's game goes to the console that came apart from it.");
    while (ok && left) {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t;
        int r;
        for (int k = 0; k < READ_MAX && (r = recv_one(&in, &h, &from, k ? 0u : 1000u)) != 0; k++) {
            if (r == 1)
                host_packet(&in, &h, &from);
            else if (r == -1)
                host_other(&h, &from);
        }
        t = now_us();
        if (t - merged_us >= 8000u) {
            host_send_paced(1, t, 0); /* the frames up to the point, and keepalives */
            merged_us = t;
        }
        for (int i = 0; i < PORTS && ok; i++) {
            Peer *p = &peers[i];
            if (!(left & (1u << i)))
                continue;
            if (!p->used || p->dropped) {
                say("player %d is gone: the copy can't end", i + 1);
                ok = 0;
            } else if (cph[i].result == NETW_COPY_FAILED) {
                say("player %d couldn't put the host's game in", i + 1);
                ok = 0;
            } else if (cph[i].result == NETW_COPY_OK) {
                left &= ~(1u << i);
                say("player %d has the host's game (%.1f s; its image %s)", i + 1, (t - t0) / 1e6,
                    cph[i].hash == cph[i].expect ? "the same" : "differs: the state hashes decide");
            } else {
                if (cph[i].hashes.known && cph[i].hashes.next == cph[i].hashes.n && !cph[i].pages.b)
                    copy_build(i, img, (uint32_t)len);
                if (cph[i].result == NETW_COPY_FAILED) {
                    ok = 0;
                    continue;
                }
                copy_send(&cph[i].pages, T_PAGES, &p->addr, link_relayed(i), t);
            }
        }
        if (ok && t - t0 > COPY_TIMEOUT_US) {
            say("the copy didn't end within %u s", (unsigned)(COPY_TIMEOUT_US / 1000000u));
            ok = 0;
        }
        copy_note(t, line);
        pump_events();
    }
    free(img);
    cp.open = 0;
    if (!ok)
        regroup("the host's game couldn't be put into the console that came apart");
    cp.ended = cp.serial;
    for (int k = COPY_MAX - 1; k > 0; k--)
        cp.done[k] = cp.done[k - 1];
    cp.done[0] = f;
    for (int r = 0; r < 3; r++) {
        if (r)
            SDL_Delay(4);
        for (int i = 0; i < PORTS; i++)
            if (peers[i].used && !peers[i].dropped)
                copy_done_send(&peers[i].addr, cp.serial, NETW_COPY_RESUME, 0);
    }
    say("frame %u: the copy is done (%.1f s); every console plays on", (unsigned)f, (now_us() - t0) / 1e6);
}

static int copy_join(uint32_t f, int settled)
{
    unsigned char *mine = NULL;
    size_t mlen = 0;
    uint64_t t0 = now_us(), done_us = 0, input_us = 0, newhash = 0;
    int here = (cp.targets & (1u << local_port)) != 0, restored = 0;
    unsigned result = here ? 0 : NETW_COPY_WAITING;

    if (here) {
        mlen = settled ? gdl_net_image(f, &mine) : 0;
        if (!mlen) {
            say("frame %u: the copy point, but %s", (unsigned)f,
                settled ? "this build can't make an image of its game (no gdl.canon?)" : "its pads didn't all come");
            result = NETW_COPY_FAILED;
        } else {
            unsigned char *dg = NULL;
            size_t dn = gdl_net_image_digest(mine, mlen, &dg);
            if (!dn) {
                free(dg);
                say("frame %u: the copy point, but this console's image has no digest", (unsigned)f);
                result = NETW_COPY_FAILED;
            } else {
                copy_out_set(&cp_out, dg, (uint32_t)dn);
                say("frame %u: the copy point; this console's game is a %u KB image (digest %u KB)", (unsigned)f,
                    (unsigned)(mlen / 1024), (unsigned)(dn / 1024));
            }
        }
    }
    while (!cp.resumed) {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t;
        int r;
        for (int k = 0; k < READ_MAX && (r = recv_one(&in, &h, &from, k ? 0u : 1000u)) != 0; k++) {
            if (r == 1)
                join_packet(&in, &h, &from); /* a regroup's bye leaves from in there */
        }
        t = now_us();
        if (t - input_us >= 8000u) {
            join_send_paced(1, t);
            input_us = t;
        }
        if (here && !result) {
            copy_send(&cp_out, T_PAGEHASH, &host_addr, link_relayed((int)host_port), t);
            if (cp_in.known && cp_in.next == cp_in.n) {
                unsigned char *img = NULL, *again = NULL;
                size_t len = gdl_net_image_apply(mine, mlen, cp_in.b, cp_in.len, &img);
                int rc = len && !copy_fail_test ? gdl_net_image_put(img, len) : -1;
                restored = rc == 0;
                result = restored ? NETW_COPY_OK : NETW_COPY_FAILED;
                if (restored) {
                    size_t n2 = gdl_net_image(f, &again);
                    newhash = n2 ? gdl_net_image_hash(again, n2) : 0;
                    free(again);
                    say("the host's game is in (%.1f s from the copy point; %u KB came)", (t - t0) / 1e6,
                        (unsigned)(cp_in.len / 1024));
                } else {
                    say("the host's game couldn't be put in (%d)", rc);
                }
                free(img);
            }
        }
        if (result && t - done_us >= 100000u) {
            copy_done_send(&host_addr, cp.seen, result, newhash);
            done_us = t;
        }
        if (t - host_heard_us > timeout_us)
            join_lost_check(f, t); /* gone: it keeps every joiner posted while it copies */
        if (t - t0 > COPY_TIMEOUT_US + 10000000u)
            join_end(3, "Connection lost", "The host didn't finish putting the games back together.");
        copy_note(t, here ? "The host's game is coming to this console." : "The host's game goes to another console.");
        pump_events();
    }
    free(mine);
    copy_in_free(&cp_in);
    copy_out_free(&cp_out);
    say("frame %u: the host ended the copy; playing on", (unsigned)f);
    return restored;
}

/* rollback.c, at the copy point's frame end (settled: every pad up to it
 * final and the frames up to it ran on them): 1 when this console's game
 * is the host's now (rollback.c starts its slots and checkpoints again). */
int gdl_net_copy_point(uint32_t f, int settled)
{
    int restored = 0;
    char path[1200];

    gdl_net_copy_at = 0;
    if (!active || f != cp.at)
        return 0;
    desync_write(f, 0, path, sizeof path); /* the game that came apart, before the host's replaces it */
    if (mode == 1)
        copy_host(f, settled);
    else
        restored = copy_join(f, settled);
    deadline_us = now_us(); /* the pace from now: the wait wasn't a frame's */
    return restored;
}

/* Every console back to the host's lobby, no save written (the owner's
 * pick: everyone keeps their own last save). */
static void regroup(const char *why)
{
    char path[1200];

    desync_write((uint32_t)gdl_clock_frame(), 0, path, sizeof path);
    say("%s: every console goes back to the host's lobby to start again (no save written)", why);
    stats_end();
    say_sizes();
    gdl_net_copy_at = 0;
    if (mode == 1) {
        send_bye(NETW_BYE_REGROUP);
        active = 0;
        to_title(0, rejoin_handoff(1));
    }
    regroup_join();
}

/* A joiner: to the host's lobby, which it finds again where it was. */
static void regroup_join(void)
{
    static char next[160];

    if (online) {
        online_leave(); /* its place is free, and kept for it, when it asks again */
        snprintf(next, sizeof(next), "join-online;GDL_NET_ROOM=%s;GDL_NET_BACK=1", room_code);
    } else {
        const struct sockaddr_in *a = first_host_addr.sin_addr.s_addr ? &first_host_addr : &host_addr;
        uint32_t ip = ntohl(a->sin_addr.s_addr);
        snprintf(next, sizeof(next), "join;GDL_NET_ADDRESS=%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255,
                 (ip >> 8) & 255, ip & 255, (unsigned)ntohs(a->sin_port));
    }
    active = 0;
    to_title(0, next);
}

/* Leaving mid-game (docs/netplay.md, "Leaving"): BACK and START held
 * together for LEAVE_HOLD_US on this console's pad (- and + on the Switch,
 * Escape and Enter on the PC's keyboard), or GDL_NET_LEAVE_AT=frame
 * (tests). The host ends the game for everyone; a joiner leaves it and the
 * others play on. Either goes back to its start screen. */
#define LEAVE_HOLD_US 2000000u
static uint32_t leave_at;
static uint64_t leave_held_us;
static char late_end_how[16]; /* GDL_NET_LATE_END (tests) */
static void late_end_test(void);

static int leave_wanted(uint32_t n)
{
    GdlNetPad p;

    if (leave_at && n >= leave_at)
        return 1;
    gdl_pad_local_state(&p);
    if ((p.buttons & 0x0030) != 0x0030) { /* XINPUT_GAMEPAD_START | BACK */
        leave_held_us = 0;
        return 0;
    }
    if (!leave_held_us)
        leave_held_us = now_us();
    return now_us() - leave_held_us >= LEAVE_HOLD_US;
}

/* The host goes back to its lobby (the room kept, rejoin_handoff), a
 * joiner to its start screen. */
static void session_leave(uint32_t n)
{
    const char *next = NULL;
    int others = 0;

    for (int i = 0; i < PORTS; i++)
        others |= mode == 1 && peers[i].used && !peers[i].dropped;
    if (others && mesh_on && gdl_net_rollback_window > 0) {
        /* The others go on with a new host (docs/netplay.md, "Host
         * migration"); this one goes to its start screen. */
        say("frame %u: the host leaves the game; it goes on with the others (a new host); back to the start screen",
            (unsigned)n);
        stats_end();
        say_sizes();
        send_bye(NETW_BYE_HANDOVER);
        active = 0;
        handed_over = 1;
        to_title(0, NULL);
    }
    say(mode == 1 ? "frame %u: the host ends the game; back to its lobby"
                  : "frame %u: leaving the game; back to the start screen",
        (unsigned)n);
    stats_end();
    say_sizes();
    send_bye(mode == 1 ? NETW_BYE_LOBBY : NETW_BYE_LEFT);
    active = 0;
    if (mode == 1)
        next = rejoin_handoff(0);
    to_title(0, next);
}

void gdl_net_close(int keep_room)
{
    if (sock == BAD_SOCK)
        return;
    if (!keep_room)
        online_leave();
    close_sock(sock);
    sock = BAD_SOCK;
    active = 0;
}

void gdl_net_frame(void)
{
    uint32_t n = (uint32_t)gdl_clock_frame();
    uint64_t t;

    if (!active || gdl_net_replaying)
        return;
    if (cu.on) {
        if (!cu.live || !cu.go)
            catchup_frame(n);
        if (!cu.live || !cu.go)
            return;
        cu_switch(n);
    }
    if (cu.j && n >= cu.j)
        gdl_store_resume_live();
    if (cu.fast && n >= final_through) {
        cu.fast = 0;
        pace = cu.pace_was;
        deadline_us = now_us();
        say("caught up at frame %u: playing live", (unsigned)n);
    }
    late_end_test();
    if (leave_wanted(n))
        session_leave(n);
    if (beat_us && n % beat_every == 0) {
        uint64_t until = now_us() + beat_us;
        while (now_us() < until)
            SDL_Delay(until - now_us() > 1500u ? 1 : 0);
    }
    t = now_us();
    if (cut_frame && n == cut_frame) {
        cut_until_us = t + (uint64_t)cut_ms * 1000u;
        say("GDL_NET_CUT: frame %u, %s cut for %u ms", (unsigned)n,
            cut_direct ? "the direct paths" : "the network", cut_ms);
    }
    if (rebind_frame && n == rebind_frame) {
        say("GDL_NET_REBIND: frame %u, as after a wake", (unsigned)n);
        gdl_net_wake();
    }
    deadline_us = pace ? deadline_us + (uint64_t)((int64_t)FRAME_US + sync_us + skew_us) : 0;
    /* Far behind (a long load, a stall): start the pace again from now
     * instead of running frames back to back to catch up. */
    if (t > deadline_us + 2 * FRAME_US)
        deadline_us = t;
    mid_at_us = pace ? t + (uint64_t)((int64_t)FRAME_US + sync_us + skew_us) / 2u : t;
    if (pace && mid_at_us > deadline_us)
        mid_at_us = deadline_us;
    if (mode == 1) {
        host_frame(n);
        if (mode == 2)
            join_frame(n); /* it handed the host's place over in the frame's wait */
    } else {
        join_frame(n);
        if (mode == 1)
            host_frame(n); /* it took the host's place in the frame's wait */
    }
    chat_tick(n);
    if (mig.said_until_us && now_us() < mig.said_until_us && gdl_net_notice_hook)
        gdl_net_notice_hook(mig.said, "");
    else if (tell.until_us && now_us() < tell.until_us && gdl_net_notice_hook)
        gdl_net_notice_hook(tell.text, tell.line);
    log_finals();
    late_seats_in();
    /* A desync: the games can't be brought back together (only pads cross
     * the network), so every console writes what it has and stops, at the
     * same frame, DESYNC_GRACE after the hash that differed. By then a
     * joiner has heard of it from the host, and the frame's pads went out. */
    if (desync_frame != UINT32_MAX && (n == desync_frame + DESYNC_GRACE || host_gone_stop))
        desync_stop_now(n);
    /* Only the host compares hashes; a joiner hears of a desync from it. */
    if (n % 900 == 0 && mode == 1)
        say("frame %u: %u state checks matched%s", (unsigned)n, checks_ok,
            desync_frame != UINT32_MAX ? ", DESYNCED" : "");
    else if (n % 900 == 0)
        say("frame %u: state hashes sent to the host%s; time sync %+d us a frame (ahead of need: at the host "
            "%.1f frames, here %.1f)",
            (unsigned)n, desync_frame != UINT32_MAX ? ", DESYNCED" : ", no desync reported", sync_us,
            avg_there / 256.0, avg_here / 256.0);
    if (n % 900 == 0 && ss.frames) {
        char line[512];
        stats_line(line, sizeof(line));
        say("stats so far: %s", line);
    }
}

/* Rollback (src/game/rollback.c): leaving gameplay, wait until every
 * console's pads up to frame f are known, as a lockstep frame would, so a
 * last misprediction is put right before a load. Pumps the network the
 * way a frame's wait does, and drops a player gone quiet at the session's
 * timeout as one does: without that a player that crashed just before a
 * load froze everyone for 5 s a frame here, up to 45 s, and the load then
 * ran on predicted pads. Gives up only past the timeout. */
static void best_try(uint32_t n, int lockstep);
static void best_send(void);

/* Who gdl_net_wait_final waits for, on screen and in the log as a frame's
 * own wait has it: the title, the select screen, the menus and a load. A
 * wait inside a frame (a load's, past the clock's frame) shows it later:
 * the picture may be half drawn, and consoles seldom load as fast as each
 * other. */
#define LOAD_SAYS_US 2000000u
static void wait_notice(uint32_t f, uint64_t waited, uint64_t *told)
{
    uint64_t t = now_us();
    char who[64];

    if (waited < STALL_US || (f > gdl_clock_frame() && waited < LOAD_SAYS_US))
        return;
    if (mode == 1)
        host_waits_for(who, sizeof(who), f);
    else
        join_waits_for(who, sizeof(who), t);
    if (waited > 1000000u && t - *told > 2000000u) {
        say("frame %u: waiting for %s", (unsigned)f, who);
        *told = t;
    }
    if (mode == 1)
        host_notice(waited, who, f);
    else
        join_notice(waited, who);
}

void gdl_net_wait_final(uint32_t f)
{
    uint64_t t0 = now_us(), told = 0;

    /* Rollback's barrier (a load): Best connection hosts may hand over
     * here (best_try). */
    if (cu.on && !cu.live) {
        catchup_fill(f + 8);
        return;
    }
    if (cu.on) {
        cu.frame = f + 1;
        catchup_fill(f + 8);
        while (final_through < f && !cu.broken && !cu.go) {
            cu_pump(2000);
            catchup_fill(f + 8);
            pump_events();
        }
        late_seats_in();
        if (!cu.go || final_through >= f)
            return;
        cu_switch(f + 1); /* the rest of the wait as any joiner's */
    }
    if (mode == 1)
        best_try(f, 1);

    while (active && final_through < f && now_us() - t0 < timeout_us + 5000000u) {
        if (mode == 1) {
            Buf in;
            NetHeader h;
            struct sockaddr_in from;
            int r;
            for (int k = 0; k < READ_MAX && (r = recv_one(&in, &h, &from, 0)) != 0; k++)
                if (r == 1)
                    host_packet(&in, &h, &from);
                else if (r == -1)
                    host_other(&h, &from);
            /* The new host's first merged pads came (host_to_joiner): this
             * console is a joiner from here, its merging done. Merging on
             * made frames S on again as a host whose place is gone (port 0
             * out, its own pads as the new host's), final here before the
             * new host's own came: the old host alone played them so. */
            if (mode != 1)
                continue;
            {
                /* Merged pads on progress, and again every 8 ms as a
                 * frame's wait sends them: a new host's first ones (Best
                 * connection hosts) are what turn the old host into a
                 * joiner, and it has nothing to merge until then. */
                uint64_t t = now_us();
                int progress = host_finalize();
                int due = progress || t - last_send_us >= 8000u;
                host_send_paced(due, t, 0);
                if (due)
                    last_send_us = t;
            }
            best_send();
            late_tick();
            if (host_lost_check(f, now_us()))
                continue;
        } else {
            join_recv_all();
            mig_tick();
            if (mode == 2) {
                join_send_paced(1, now_us());
                join_lost_check(f, now_us());
            }
        }
        if (now_us() - t0 > 100000u)
            pump_events();
        if (active && final_through < f)
            wait_notice(f, now_us() - t0, &told);
        SDL_Delay(1);
    }
    late_seats_in();
}

int gdl_net_port_connected(int port)
{
    Merged *m = slot((uint32_t)gdl_clock_frame());
    if (port < 0 || port >= PORTS)
        return 0;
    if (m->frame != (uint32_t)gdl_clock_frame() || !m->final)
        return (start_mask >> port) & 1;
    return (m->mask >> port) & 1;
}

void gdl_net_port_state(int port, GdlNetPad *st)
{
    Merged *m = slot((uint32_t)gdl_clock_frame());
    memset(st, 0, sizeof(*st));
    if (port < 0 || port >= PORTS || m->frame != (uint32_t)gdl_clock_frame() || !m->final)
        return;
    if (m->mask & (1u << port)) {
        *st = m->pad[port];
        st->buttons &= (uint16_t)~GDL_NET_MOVIE_BITS; /* the movie tag is the port's, not the game's */
    }
}

/* Movies (include/gdl_net.h): every console counts the movies alike, and
 * a console done with movie k puts tag k (1-15) in its pads' top bits. */
static unsigned movie_seq;
static int movie_in, movie_done_here;

static unsigned movie_tag(void)
{
    return movie_seq % 15u + 1u;
}

/* Quick chat (net_chat.h, docs/netplay.md "Quick chat") ---------------------
 *
 * Outside the game: the combo's buttons come out of this console's pad
 * before the pad goes into a frame (so every console plays the same pads
 * with or without chat), and the messages go in packets of their own. */
static NetcInput chat_in;
static NetcRate chat_rate;
static NetcSeen chat_seen;
static unsigned chat_serial;
static struct {
    int phrase, left;
    unsigned serial;
    uint64_t next_us;
} chat_out;
/* GDL_NET_CHAT_AT=frame:phrase[,frame:phrase...] (tests): this console
 * says those at those frames, as if from the pad. */
#define CHAT_AT_MAX 8
static uint32_t chat_at_frame[CHAT_AT_MAX];
static int chat_at_phrase[CHAT_AT_MAX], chat_at_n;

/* A message said here or heard: shown once (copies and the second path's
 * dropped). */
static void chat_show(int port, unsigned serial, int phrase)
{
    if (!netc_fresh(&chat_seen, port, serial, now_us()))
        return;
    say("quick chat: player %d: %s", port + 1, netc_phrase(phrase));
    if (gdl_net_chat_hook)
        gdl_net_chat_hook(port, phrase);
}

/* One copy of this console's message: the host's to every joiner in the
 * game; a joiner's to the host and to each joiner it has a direct path to
 * (the host passes it on to the rest, so a copy reaches every console
 * either way). */
static void chat_send_copy(void)
{
    Buf o;

    header(&o, T_CHAT);
    {
        unsigned char b[NETC_BYTES];
        netc_put(b, local_port, chat_out.serial, chat_out.phrase);
        pbytes(&o, b, sizeof(b));
    }
    if (mode == 1) {
        for (int i = 0; i < PORTS; i++)
            if (i != (int)host_port && peers[i].used && !peers[i].dropped && peers[i].addr.sin_family)
                send_to(&peers[i].addr, &o);
        return;
    }
    send_to(&host_addr, &o);
    for (int k = 0; k < PORTS; k++) {
        struct sockaddr_in to;
        if (!mesh_with(k))
            continue;
        if (online)
            stand_in(&to, (unsigned)k);
        else
            to = mates[k].addr;
        send_to(&to, &o);
    }
}

/* This console's player says a phrase: shown here at once, sent now and
 * again NETC_COPIES - 1 times (chat_tick), unless it's too soon after the
 * last one. */
static void chat_say(int phrase)
{
    if (!active || !netc_phrase(phrase))
        return;
    if (!netc_rate_ok(&chat_rate, now_us())) {
        say("quick chat: %s not sent (too soon after the last)", netc_phrase(phrase));
        return;
    }
    chat_out.phrase = phrase;
    chat_out.serial = ++chat_serial & 0xFFu;
    chat_out.left = NETC_COPIES;
    chat_out.next_us = 0;
    chat_show(local_port, chat_out.serial, phrase);
}

/* Each frame: the message's copies when due; GDL_NET_CHAT_AT's phrases. */
static void chat_tick(uint32_t n)
{
    uint64_t t = now_us();

    for (int i = 0; i < chat_at_n; i++)
        if (chat_at_frame[i] == n)
            chat_say(chat_at_phrase[i]);
    if (chat_out.left > 0 && t >= chat_out.next_us) {
        chat_send_copy();
        chat_out.left--;
        chat_out.next_us = t + NETC_COPY_US;
    }
}

/* The host: a joiner's message, passed on to every other joiner (as the
 * host's own packet: a joiner takes the host's by its port) and shown. A
 * joiner speaks only for itself. */
static void chat_from_joiner(int i, Buf *in)
{
    int port, phrase;
    unsigned serial;
    Buf o;
    unsigned char b[NETC_BYTES];

    if (!active || !netc_get(in->r, in->left, &port, &serial, &phrase) || port != i)
        return;
    header(&o, T_CHAT);
    netc_put(b, port, serial, phrase);
    pbytes(&o, b, sizeof(b));
    for (int k = 0; k < PORTS; k++)
        if (k != i && k != (int)host_port && peers[k].used && !peers[k].dropped && peers[k].addr.sin_family)
            send_to(&peers[k].addr, &o);
    chat_show(port, serial, phrase);
}

/* A joiner: a message from the host (anyone's, passed on) or from another
 * joiner straight (its own). */
static void chat_heard(const NetHeader *h, Buf *in)
{
    int port, phrase;
    unsigned serial;

    if (!active || !key || h->key != key || h->peer >= PORTS)
        return;
    if (!netc_get(in->r, in->left, &port, &serial, &phrase) || port == local_port)
        return;
    if (h->peer != host_port && h->peer != (unsigned)port)
        return;
    chat_show(port, serial, phrase);
}

const char *gdl_net_chat_phrase(int phrase)
{
    return netc_phrase(phrase);
}

/* The F keys' bits for netc_input: bit i while F(i+1) is down. */
static unsigned chat_keys(void)
{
    int n = 0;
    const uint8_t *k = gdl_pad_keys(&n);
    unsigned bits = 0;

    if (!k)
        return 0;
    for (int i = 0; i < NETC_PHRASES; i++)
        if (SDL_SCANCODE_F1 + i < n && k[SDL_SCANCODE_F1 + i])
            bits |= 1u << i;
    return bits;
}

/* This console's pad for a frame, with the movie tag while it's done. */
static void local_pad(GdlNetPad *p)
{
    int said;

    gdl_pad_local_state(p);
    said = netc_input(&chat_in, p, chat_keys());
    if (said >= 0)
        chat_say(said);
    p->buttons &= (uint16_t)~GDL_NET_MOVIE_BITS;
    if (movie_in && movie_done_here)
        p->buttons |= (uint16_t)(movie_tag() << GDL_NET_MOVIE_SHIFT);
}

void gdl_net_movie_begin(void)
{
    movie_seq++;
    movie_in = 1;
    movie_done_here = 0;
    say("movie %u: frame %u", movie_seq, (unsigned)gdl_clock_frame());
}

void gdl_net_movie_done(void)
{
    if (movie_in && !movie_done_here) {
        movie_done_here = 1;
        say("movie %u: done here at frame %u; waiting for the others", movie_seq, (unsigned)gdl_clock_frame());
    }
}

int gdl_net_movie_all_done(void)
{
    uint32_t f = (uint32_t)gdl_clock_frame();
    Merged *m = slot(f);

    if (!movie_in)
        return 1;
    /* The session ended mid-movie: this console alone decides. */
    if (!active)
        return movie_done_here;
    if (m->frame != f || !m->final)
        return 0;
    for (int i = 0; i < PORTS; i++)
        if ((m->mask & (1u << i)) && ((m->pad[i].buttons & GDL_NET_MOVIE_BITS) >> GDL_NET_MOVIE_SHIFT) != movie_tag())
            return 0;
    return 1;
}

void gdl_net_movie_end(void)
{
    if (movie_in)
        say("movie %u: over at frame %u", movie_seq, (unsigned)gdl_clock_frame());
    movie_in = 0;
    movie_done_here = 0;
}

/* The lobby's roster ------------------------------------------------------------
 *
 * docs/netplay.md, "The lobby": each joiner marks itself ready (T_READY);
 * the host's Start waits until every joiner is. The host sends every
 * joiner the roster (T_ROSTER): who is in, who is ready, and each link's
 * round trip, loss and path, for the signal bars. The host may remove a
 * joiner from its lobby; that address can't join the room again. */
#define ROSTER_EVERY_US 250000u
#define READY_EVERY_US 500000u
#define REMOVED_MAX 16
static int ready_here;          /* a joiner: ready now */
static int ready_sent;          /* a joiner: what the host last heard (-1 nothing yet) */
static unsigned ready_serial;   /* a joiner: the settings' serial it last sent with it */
static uint64_t ready_last_us;  /* a joiner: the last T_READY */
static long ready_after_ms;     /* GDL_NET_READY: ms after the welcome it becomes ready by itself (-1 never) */
static uint64_t welcomed_us;
static int remove_req;          /* the host: a port the screen asked to remove */
static uint32_t removed_ip[REMOVED_MAX]; /* the host, a LAN: addresses removed (network order) */
static int removed_n;
static int kick_player;         /* GDL_NET_KICK=N[:ms]: the player the host removes by itself (tests) */
static uint64_t kick_after_us;  /* ... that long after it is in (2 s) */

void gdl_net_lobby_ready(int ready)
{
    if (mode == 2)
        ready_here = ready != 0;
}

void gdl_net_lobby_remove(int port)
{
    if (mode == 1 && port >= 1 && port < PORTS)
        remove_req = port;
}

static int lobby_removed(const struct sockaddr_in *a)
{
    for (int k = 0; k < removed_n; k++)
        if (removed_ip[k] == a->sin_addr.s_addr)
            return 1;
    return 0;
}

/* Every joiner in is ready. */
static int host_ready_all(void)
{
    for (int i = 1; i < PORTS; i++)
        if (peers[i].used && !peers[i].ready)
            return 0;
    return 1;
}

/* The host's lobby, every pass: its own roster for its screen, and every
 * ROSTER_EVERY_US the same to each joiner. */
static uint64_t roster_last_us;

/* T_ROSTER: port i's two addresses. A LAN: where the host hears it from.
 * Online: its public and local ones as the server gave them (S_JOINED), for
 * the joiners' punch to each other. */
static void roster_addrs(Buf *o, int i)
{
    struct sockaddr_in none;
    const struct sockaddr_in *pub = &none, *loc = &none;

    memset(&none, 0, sizeof(none));
    if (peers[i].used && !online) {
        pub = &peers[i].addr;
    } else if (peers[i].used && links[i].known) {
        pub = &links[i].pub;
        loc = &links[i].loc;
    }
    put_addr(o, pub);
    put_addr(o, loc);
}

static void host_roster(void)
{
    uint64_t t = now_us();
    Buf o;

    lobby.in_mask = lobby.ready_mask = 1u << host_port; /* the host is always ready */
    for (int i = 0; i < PORTS; i++)
        for (int k = 0; k < PORTS; k++)
            lobby.mesh_ping[i][k] = i > 0 && k > 0 && i != k && peers[i].used && peers[k].used &&
                                            peers[i].mesh_heard ? peers[i].mesh_ms[k] : -1;
    lobby.path[0] = online ? GDL_NET_PATH_DIRECT : GDL_NET_PATH_LAN;
    lobby.ping[0] = 0;
    lobby.loss[0] = 0;
    for (int i = 1; i < PORTS; i++) {
        if (!peers[i].used) {
            lobby.ping[i] = lobby.loss[i] = -1;
            continue;
        }
        lobby.in_mask |= 1u << i;
        if (peers[i].ready)
            lobby.ready_mask |= 1u << i;
        if (!online)
            lobby.path[i] = GDL_NET_PATH_LAN;
    }
    /* After a takeover port 0 may be a joiner's (late_seat_open). */
    if (host_port && peers[0].used)
        lobby.in_mask |= 1u;
    lobby.all_ready = host_ready_all();
    if (t - roster_last_us < ROSTER_EVERY_US)
        return;
    roster_last_us = t;
    header(&o, T_ROSTER);
    p8(&o, lobby.in_mask);
    p8(&o, lobby.ready_mask);
    for (int i = 0; i < PORTS; i++) {
        p16(&o, lobby.ping[i] < 0 ? 0xFFFFu : lobby.ping[i] > 0xFFFE ? 0xFFFEu : (unsigned)lobby.ping[i]);
        p8(&o, lobby.loss[i] < 0 ? 0xFFu : (unsigned)lobby.loss[i]);
        p8(&o, (unsigned)lobby.path[i]);
    }
    p8(&o, (unsigned)lobby.rollback);
    room_put(&o);
    for (int i = 1; i < PORTS; i++)
        roster_addrs(&o, i);
    for (int i = 1; i < PORTS; i++)
        for (int k = 1; k < PORTS; k++) {
            int ms = lobby.mesh_ping[i][k];
            p16(&o, mesh_ms_wire(ms));
        }
    if (host_port)
        roster_addrs(&o, 0);
    for (int i = 0; i < PORTS; i++)
        if (peers[i].used && i != (int)host_port)
            send_to(&peers[i].addr, &o);
}

/* The host takes joiner i out of its lobby: it hears so (T_BYE "removed"),
 * and its address may not join this room (online: the server keeps that;
 * a LAN: this host) for the room's life. */
static void host_remove(int i)
{
    Buf o;

    if (i < 1 || i >= PORTS || !peers[i].used)
        return;
    header(&o, T_BYE);
    p8(&o, NETW_BYE_REMOVED);
    for (int r = 0; r < 3; r++) {
        if (r)
            SDL_Delay(4);
        send_to(&peers[i].addr, &o);
    }
    if (online) {
        rejoin_drop(i, 1);
    } else if (removed_n < REMOVED_MAX && !lobby_removed(&peers[i].addr)) {
        removed_ip[removed_n++] = peers[i].addr.sin_addr.s_addr;
    }
    resume_until[i] = 0;
    memset(resume_token[i], 0, sizeof resume_token[i]);
    peers[i].used = 0;
    say("player %d removed by the host; that address can't join this room again (%d in all)", i + 1,
        1 + peers[1].used + peers[2].used + peers[3].used);
}

/* A joiner in the lobby, every pass once welcomed: GDL_NET_READY's ready by
 * itself, and T_READY on a change and every READY_EVERY_US. */
static void join_ready_tick(void)
{
    uint64_t t = now_us();
    Buf o;

    if (ready_after_ms >= 0 && !ready_here && t - welcomed_us >= (uint64_t)ready_after_ms * 1000u) {
        ready_here = 1;
        ready_after_ms = -1;
    }
    lobby.ready = ready_here;
    if (ready_here)
        lobby.room_changed = 0;
    if (ready_here == ready_sent && ready_serial == room_serial && t - ready_last_us < READY_EVERY_US)
        return;
    if (ready_here != ready_sent)
        say(ready_here ? "ready" : "not ready");
    ready_sent = ready_here;
    ready_serial = room_serial;
    ready_last_us = t;
    header(&o, T_READY);
    p8(&o, (unsigned)ready_here);
    p8(&o, room_serial);
    for (int k = 0; k < PORTS; k++) {
        int ms = mesh_ms_here(k);
        p16(&o, mesh_ms_wire(ms));
    }
    send_to(&host_addr, &o);
}

/* T_ROSTER: where joiner i is, for the mesh. */
static void roster_mate(Buf *in, int i, unsigned in_mask)
{
    unsigned char b[12];
    struct sockaddr_in pub, loc;

    for (int j = 0; j < 12; j++)
        b[j] = (unsigned char)g8(in);
    read_addr(b, &pub);
    read_addr(b + 6, &loc);
    if (in->bad || i == local_port || ((in_mask >> i) & 1) == 0 || !mesh_on)
        return;
    if (!online && addr_ok(&pub) && !mates[i].known) {
        mates[i].addr = pub;
        mates[i].known = 1;
        say("player %d is at %s: sending it this console's pads too", i + 1, addr_str(&pub));
    } else if (online && !links[i].known && (addr_ok(&pub) || addr_ok(&loc))) {
        /* Online: a punch to it as to the host (punch_tick); its
         * pads come only over a direct path. */
        links[i].pub = pub;
        links[i].loc = loc;
        links[i].known = 1;
        links[i].path = GDL_NET_PATH_TRYING;
        links[i].punch_from = links[i].last_punch = 0;
        say("player %d: trying a direct path to it for the pads", i + 1);
    }
}

/* A joiner: the host's roster. Its own link's path stays its own. */
static void join_roster(Buf *in)
{
    unsigned in_mask = g8(in), ready_mask = g8(in), rb;
    int ping[PORTS], loss[PORTS], path[PORTS];

    for (int i = 0; i < PORTS; i++) {
        unsigned ms = g16(in), l = g8(in), pa = g8(in);
        ping[i] = ms == 0xFFFFu ? -1 : (int)ms;
        loss[i] = l == 0xFFu ? -1 : (int)l;
        path[i] = pa <= GDL_NET_PATH_LAN ? (int)pa : GDL_NET_PATH_TRYING;
    }
    rb = in->left ? g8(in) : 0;
    if (in->bad)
        return;
    room_get(in);
    if (in->left >= NETW_ROSTER_MESH_BYTES) {
        /* The other joiners' addresses, and their round trips. */
        for (int i = 1; i < PORTS; i++)
            roster_mate(in, i, in_mask);
        for (int i = 1; i < PORTS; i++)
            for (int k = 1; k < PORTS; k++) {
                unsigned ms = g16(in);
                if (!in->bad && i != local_port)
                    lobby.mesh_ping[i][k] = i == k ? -1 : mesh_ms_read(ms);
            }
        if (in->left >= NETW_ROSTER_FIRST_BYTES)
            roster_mate(in, 0, in_mask);
        mesh_lobby_row();
    }
    /* The host's lobby.rollback; a joiner that asked for rollback and hears
     * 0 (an older host) runs in lockstep too. */
    lobby.rollback = rb == 1 ? 1 : rb == 2 || rollback_want ? 2 : 0;
    lobby.in_mask = in_mask & 0xF;
    lobby.ready_mask = ready_mask & 0xF;
    lobby.players = bits4(lobby.in_mask);
    for (int i = 0; i < PORTS; i++) {
        lobby.loss[i] = loss[i];
        if (i != 0 && i != local_port)
            lobby.ping[i] = ping[i];
        if (!online || (i != 0 && i != local_port))
            lobby.path[i] = path[i];
    }
}

/* Rejoining -------------------------------------------------------------------
 *
 * Everything about a console coming back to a game it left or lost
 * (docs/netplay.md, "Rejoining"), in one place:
 *
 * - Mid-game, a console that isn't in the game (a joiner the host dropped,
 *   back from its start screen) finds the host and says hello:
 *   rejoin_refuse tells it the game has started (T_REJECT PLAYING).
 *   ROLLBACK HOOK: this is where drop-in would go. With the game state sent
 *   over (a save-state transfer), rejoin_refuse would instead welcome the
 *   console into its kept port, send it the state of a frame, and add its
 *   pads to the merged pads from the frame after; the host's frame loop and
 *   the joiner's need nothing else from this section.
 * - In the host's lobby, a joiner silent for the [net] timeout is let go
 *   (rejoin_lobby_tick); one that left or was dropped keeps its place for
 *   its address for KEEP_US (rejoin_drop), so joining again (by address on
 *   a LAN, by the code online) makes it the same player (rejoin_seat;
 *   online the server keeps the place, S_DROP).
 * - After a game the host goes back to its lobby with the same room
 *   (online) or port (LAN) and the kept places (rejoin_handoff, then
 *   rejoin_restore in the next run); the joiners go to their start screens
 *   ("The host is back in its lobby") and join again. */
#define KEEP_US 300000000ull /* 5 minutes, as the server's -rejoin-for */
#define S_DROP 15
static struct {
    uint32_t ip; /* network order; 0 none */
    uint64_t until_us;
} kept[PORTS];

/* Joiner i is out of the host's game or lobby: its place is kept for its
 * address. Online the server keeps it (and frees the member); removed: the
 * server lets that address into the room no more. */
static void rejoin_drop(int i, int removed)
{
    if (i < 0 || i >= PORTS)
        return;
    if (online && mode == 1) {
        /* Removed: its public address, so the host itself refuses it too
         * (a server from before S_DROP lets it back in). */
        if (removed && links[i].known && links[i].pub.sin_addr.s_addr && removed_n < REMOVED_MAX &&
            !lobby_removed(&links[i].pub))
            removed_ip[removed_n++] = links[i].pub.sin_addr.s_addr;
        /* Whoever takes the place next has its own addresses. */
        memset(&links[i], 0, sizeof(links[i]));
    }
    if (online && room_state == 1 && mode == 1) {
        unsigned char b[13];
        b[0] = (unsigned char)room_handle;
        b[1] = (unsigned char)(room_handle >> 8);
        b[2] = (unsigned char)swap_place((unsigned)i);
        for (int k = 0; k < 8; k++)
            b[3 + k] = (unsigned char)(room_key >> (8 * k));
        b[11] = (unsigned char)(removed != 0);
        /* In a game: the seat is kept for nobody, its player having left on
         * purpose, so nor need the place be. (Padding to an older server,
         * which keeps it.) */
        b[12] = (unsigned char)(active && !(resume_until[i] && now_us() < resume_until[i]));
        server_send(S_DROP, b, sizeof(b), 32);
        return;
    }
    if (!online && i != (int)host_port && !removed && peers[i].addr.sin_addr.s_addr) {
        kept[i].ip = peers[i].addr.sin_addr.s_addr;
        kept[i].until_us = now_us() + KEEP_US;
    }
}

/* A LAN host's lobby: the port for a new joiner from `from`. Its kept one,
 * else the first free that nobody's kept, else the free one whose keeping
 * ends first (a kept place never keeps the room full). -1 when full. */
static int rejoin_seat(const struct sockaddr_in *from)
{
    uint64_t t = now_us();
    int best = -1;

    for (int i = 1; i < PORTS; i++)
        if (!peers[i].used && kept[i].ip == from->sin_addr.s_addr && t < kept[i].until_us)
            return i;
    for (int i = 1; i < PORTS; i++)
        if (!peers[i].used && (!kept[i].ip || t >= kept[i].until_us))
            return i;
    for (int i = 1; i < PORTS; i++)
        if (!peers[i].used && (best < 0 || kept[i].until_us < kept[best].until_us))
            best = i;
    return best;
}

/* Joining mid-game (docs/netplay.md, "Joining mid-game") ---------------------
 *
 * A console that says hello once the game is under way gets a seat with no
 * player in it (online, its place in the room, if it has none), sends its
 * characters, and gets the saves the session started with, with the
 * characters of everyone who joined mid-game since (T_BLOB, then T_LATE).
 * It boots and plays the session's log from frame 0, unpaced, silent and
 * undrawn in gameplay (T_LOG, answered with T_LOGACK), while its characters
 * go to the other joiners (T_SEATRECS, T_SEATACK). Once its game is within
 * LATE_GO_GAP frames of the final ones and every joiner has its characters,
 * the host picks the frame it joins at, LATE_GO_AHEAD frames past the last
 * final one and the delay (T_LATEGO, until its first pads come): its pads
 * count from there, and the frames it still lacks come as any joiner's do
 * (T_MERGED). One console at a time.
 *
 * The seat may have had other players before (late_seat_open), and a
 * console that joins later plays all of their frames again. So a seat's
 * saves become the new player's at that player's first frame, on every
 * console (late_seats_in): until then the characters that came wait in
 * late_pend, and from then on they are in late_list with that frame, for
 * the consoles that join after. The console catching up keeps what an
 * earlier player saves in its seat off its own disk (gdl_store_load_late).
 * GDL_NET_LATE=0 refuses as before (rejoin_refuse). */
#define LATE_LIST_MAX 32                /* mid-game arrivals in one session; after them only the first players' seats' owners come back */
#define LATE_NO_FRAME UINT32_MAX        /* a first frame not known yet */
#define LATE_ENTRY 9                    /* a T_BLOB list entry's head: seat, first frame, length */
#define LATE_MAX (BLOB_MAX + 1 + LATE_LIST_MAX * (LATE_ENTRY + UP_MAX))
#define LATE_GO_GAP 90u
#define LATE_GO_AHEAD 75u
static int late_allowed = 1;
typedef struct LateRecs {
    unsigned seat;
    uint32_t frame;   /* the player's first frame */
    uint32_t len;
    unsigned char *u; /* its characters as T_CHARS brings them ("GDLU", n, records) */
} LateRecs;
static LateRecs late_list[LATE_LIST_MAX]; /* by first frame */
static int late_list_n;
static LateRecs late_pend[PORTS]; /* characters that came, whose player's first frame isn't final yet (u NULL: none) */
static uint32_t late_in_next;     /* late_seats_in: the next final frame to look at */
static uint8_t late_in_mask;      /* ... and the players of the one before it */
static unsigned late_serial; /* the host: each console joining mid-game gets the next (T_SEATRECS) */
static struct {
    int on;                  /* 1 its characters coming, 2 saves and T_LATE, 3 the log, 4 T_LATEGO */
    int seat;
    int resuming;            /* the verified original owner of a dropped seat */
    int reused;              /* a seat another player had: packets from elsewhere are that one's */
    uint8_t token[GDL_RESUME_BYTES]; /* what its hello brought to take the seat back with, once it is in */
    unsigned serial;
    struct sockaddr_in addr;
    uint64_t heard_us, sent_us, began_us, roster_us, idle_us, hello_us;
    int rollback, window;    /* its sim settings' (as a hello's in the lobby) */
    uint32_t up_len, up_next, up_chunks; /* its characters (T_CHARS), into up_got[seat] */
    unsigned char *blob;     /* the saves it gets */
    uint32_t len, chunks, blob_next;
    int heard_log;           /* a T_LOGACK came */
    uint32_t log_have;       /* log bytes it has */
    uint32_t frame;          /* the frame it plays */
    uint32_t has_final;      /* its last final frame */
    uint32_t sr_next[PORTS], sr_chunks; /* its characters to each other joiner */
    uint32_t j;
} late;

/* A console's characters as T_CHARS brings them: how many, or -1. */
static int recs_count(const unsigned char *u, uint32_t len)
{
    unsigned n = len >= 5 ? u[4] : 0xFFu;
    if (len < 5 || memcmp(u, "GDLU", 4) != 0 || n > GDL_CHAR_SLOTS || len != 5u + n * GDL_CHAR_RECORD)
        return -1;
    return (int)n;
}

/* No player came mid-game: nothing of an earlier session is left. */
static void late_forget(void)
{
    while (late_list_n)
        free(late_list[--late_list_n].u);
    for (int k = 0; k < PORTS; k++) {
        free(late_pend[k].u);
        memset(&late_pend[k], 0, sizeof(late_pend[k]));
    }
}

/* Seat's player, joining mid-game, brings these characters: they wait for
 * its first frame (late_seats_in). 0, or -1 when they don't check out. */
static int late_pend_set(unsigned seat, const unsigned char *u, uint32_t len)
{
    int n = recs_count(u, len);
    LateRecs *p = &late_pend[seat < PORTS ? seat : 0];
    unsigned char *copy;

    if (seat >= PORTS || n < 0 || gdl_store_seat_check(seat, u + 5, n) != 0 ||
        !(copy = (unsigned char *)malloc(len)))
        return -1;
    memcpy(copy, u, len);
    free(p->u);
    p->seat = seat;
    p->frame = LATE_NO_FRAME;
    p->len = len;
    p->u = copy;
    return 0;
}

static LateRecs *late_list_add(unsigned seat, uint32_t frame, unsigned char *u, uint32_t len)
{
    LateRecs *r;
    if (late_list_n >= LATE_LIST_MAX)
        return NULL;
    r = &late_list[late_list_n++];
    r->seat = seat;
    r->frame = frame;
    r->len = len;
    r->u = u;
    return r;
}

/* Seat's player has its first frame at f: the seat's saves are that
 * player's from here on. From late_pend while the game is played, from
 * late_list when a console catching up plays the frame again. Neither: the
 * player who dropped out of the seat took it back, and its saves stay. */
static void late_seat_in(unsigned seat, uint32_t f)
{
    LateRecs *p = &late_pend[seat], *r = NULL;
    int own = 0;

    mig.gone &= ~(1u << seat); /* its player before may have been a host that left */
    for (int i = 0; i < late_list_n; i++)
        if (late_list[i].seat == seat && late_list[i].frame == f)
            r = &late_list[i];
    if (!r && p->u) {
        r = late_list_add(seat, f, p->u, p->len);
        own = (int)seat == local_port;
        if (!r) {
            say("no room to keep player %u's characters; no late joins from this console", seat + 1);
            log_on = 0;
            log_off_why = "too many players joined";
            gdl_store_seat_set(seat, p->u + 5, p->u[4]);
            free(p->u);
        }
        memset(p, 0, sizeof(*p));
    }
    if (!r)
        return;
    if ((int)seat == local_port && !own ? gdl_store_seat_restore(seat, r->u + 5, r->u[4])
                                        : gdl_store_seat_set(seat, r->u + 5, r->u[4]))
        say("player %u's characters didn't go in at frame %u", seat + 1, (unsigned)f);
}

/* On a joiner in the game: seat's player is out, and whoever has the seat
 * next sends from elsewhere. On a LAN its first pads say where (mesh_packet);
 * online it goes through the server, unless its own punch finds a direct
 * path (punch_got, which wants the link known). */
static void late_seat_out(unsigned seat)
{
    Mate *m = &mates[seat];

    if (mode != 2 || cu.on || (int)seat == local_port)
        return; /* the host's peers and links start afresh at each hello */
    mesh_say_one((int)seat); /* the counts start again for the next player */
    m->known = m->stamp_ok = 0;
    m->rtt_ms = -1;
    m->packets = m->early = m->same = 0;
    if (online) {
        memset(&links[seat], 0, sizeof(links[seat]));
        links[seat].known = 1;
        links[seat].path = GDL_NET_PATH_RELAYED;
    }
}

/* The frames final since the last call, in order: whose first frame came,
 * and who is out. Called before a frame runs or runs again on them
 * (gdl_net_frame, gdl_net_wait_final), so no one reads a new player's saves
 * too early. */
static void late_seats_in(void)
{
    for (; late_in_next <= final_through; late_in_next++) {
        const Merged *m = slot(late_in_next);
        if (final_through - late_in_next >= RING || m->frame != late_in_next || !m->final)
            continue;
        for (unsigned i = 0; i < PORTS; i++)
            if ((m->mask & ~late_in_mask) >> i & 1)
                late_seat_in(i, late_in_next);
            else if ((late_in_mask & ~m->mask) >> i & 1)
                late_seat_out(i);
        late_in_mask = m->mask;
    }
}

/* The joiner: the saves T_LATE says came whole. The session's start set,
 * then each mid-game player's characters (seat, first frame, length,
 * "GDLU" block), this console's own last, its first frame still to come. */
static int late_unpack(uint32_t start_len, int resuming)
{
    const unsigned char *x = blob + start_len;
    uint32_t left = blob_len - start_len;
    unsigned n;

    late_forget();
    if (left < 1 ||
        (resuming ? gdl_store_load_resume(blob, start_len, (unsigned)local_port)
                  : gdl_store_load_late(blob, start_len, (unsigned)local_port)) != 0)
        return -1;
    n = x[0];
    x++;
    left--;
    for (unsigned k = 0; k < n; k++) {
        unsigned seat;
        uint32_t frame, len;
        unsigned char *u;
        if (left < LATE_ENTRY)
            return -1;
        seat = x[0];
        frame = x[1] | (uint32_t)x[2] << 8 | (uint32_t)x[3] << 16 | (uint32_t)x[4] << 24;
        len = x[5] | (uint32_t)x[6] << 8 | (uint32_t)x[7] << 16 | (uint32_t)x[8] << 24;
        x += LATE_ENTRY;
        left -= LATE_ENTRY;
        if (len > left || len > UP_MAX || seat >= PORTS || recs_count(x, len) < 0)
            return -1;
        if (frame == LATE_NO_FRAME) {
            if (resuming || seat != (unsigned)local_port || late_pend_set(seat, x, len) != 0)
                return -1;
        } else {
            if (!(u = (unsigned char *)malloc(len)))
                return -1;
            memcpy(u, x, len);
            if (!late_list_add(seat, frame, u, len)) {
                free(u);
                return -1;
            }
        }
        x += len;
        left -= len;
    }
    say("playing from the session's saves (in memory; this console saves only its own)");
    say_characters();
    return 0;
}

/* Whether seat i has no player: no one had it, or whoever did left or
 * dropped out, and it isn't kept for them to take back (resume_until). */
static int late_seat_open(int i)
{
    return i >= 0 && i < PORTS && i != (int)host_port && !(peers[i].used && !peers[i].dropped) &&
           !(resume_until[i] && now_us() < resume_until[i]);
}

/* A seat for a console joining mid-game; online the room's place for it, if
 * no one is in it. On a LAN the one it had before (rejoin_drop), then one
 * kept for no other console, then any. -1 none. */
static int late_seat_for(const struct sockaddr_in *from)
{
    uint64_t t = now_us();

    if (online) {
        int i = is_stand_in(from) ? (int)ntohl(from->sin_addr.s_addr) - 1 : -1;
        return late_seat_open(i) ? i : -1;
    }
    /* The first host's seat last: not every build can take it (knows). */
    if (late_seat_open(0) && kept[0].ip == from->sin_addr.s_addr && t < kept[0].until_us)
        return 0;
    for (int pass = 0; pass < 3; pass++)
        for (int i = 1; i < PORTS; i++) {
            int held = kept[i].ip && t < kept[i].until_us, its = held && kept[i].ip == from->sin_addr.s_addr;
            if (late_seat_open(i) && (pass == 0 ? its : pass == 1 ? !held : 1))
                return i;
        }
    return late_seat_open(0) ? 0 : -1;
}

/* The first host's seat ---------------------------------------------------------
 *
 * Its player 1 isn't the host: only builds from 0.9.10 on can have one that
 * came mid-game (NETW_KNOWS_FIRST_SEAT), and 0.9.9 plays with them under the
 * same net id. So the seat is given only while every console in the game
 * says it can, and once it was given, no older build gets in any more: it
 * would have to play that player's frames from the log too. A console joins
 * alone (late.on), so none comes in between unseen. */

/* T_KNOWS heard lately: from where, what, when. */
static struct {
    struct sockaddr_in from;
    unsigned what;
    uint64_t us;
} knows[PORTS];
#define KNOWS_US 1500000u

static void knows_heard(Buf *in, const struct sockaddr_in *from)
{
    unsigned what = g8(in);
    int at = 0;

    if (in->bad)
        return;
    for (int i = 0; i < PORTS; i++) {
        if (knows[i].us && same_addr(&knows[i].from, from)) {
            at = i;
            break;
        }
        if (knows[i].us < knows[at].us)
            at = i;
    }
    knows[at].from = *from;
    knows[at].what = what;
    knows[at].us = now_us();
}

static int knows_first(const struct sockaddr_in *from)
{
    for (int i = 0; i < PORTS; i++)
        if (knows[i].us && now_us() - knows[i].us < KNOWS_US && same_addr(&knows[i].from, from))
            return knows[i].what >= NETW_KNOWS_FIRST_SEAT;
    return 0;
}

/* Every joiner in the game can: 1; 0 one wasn't heard yet (a new host, a
 * player just in); -1 one can't. */
static int knows_all(void)
{
    int all = 1;

    for (int i = 0; i < PORTS; i++)
        if (peers[i].used && !peers[i].dropped) {
            if (peers[i].knows < 0)
                return -1;
            if (!peers[i].knows)
                all = 0;
        }
    return all;
}

/* The seat had a player who came mid-game. */
static int first_given(void)
{
    for (int i = 0; i < late_list_n; i++)
        if (late_list[i].seat == 0)
            return 1;
    return late_pend[0].u && late_pend[0].frame != LATE_NO_FRAME;
}

/* The console saying hello from `from` didn't say what it knows, and that
 * decides its answer: 1 for its first second (T_KNOWS goes out with every
 * hello and may have been lost), then 0, an older build. */
static struct {
    struct sockaddr_in who;
    uint64_t since, last;
} unsaid;

static int knows_wait(const struct sockaddr_in *from)
{
    uint64_t t = now_us();

    if (!unsaid.since || !same_addr(&unsaid.who, from) || t - unsaid.last > 2000000u) {
        unsaid.who = *from;
        unsaid.since = t;
    }
    unsaid.last = t;
    return t - unsaid.since < 1000000u;
}

/* Online: the server gave place k, where nobody plays, to another console.
 * It comes from the same stand-in address as the one before it, so what was
 * known of that one goes: what it could, and that it was the old host. */
static void new_console_at(int k)
{
    struct sockaddr_in at;

    stand_in(&at, (unsigned)k);
    for (int i = 0; i < PORTS; i++)
        if (knows[i].us && same_addr(&knows[i].from, &at))
            knows[i].us = 0;
    if (same_addr(&unsaid.who, &at))
        unsaid.since = 0;
    if (mig.old_until_us && same_addr(&mig.old_addr, &at))
        mig.old_until_us = 0;
}

/* A console joining, not a player yet: the host's goodbye goes to it too. */
static const struct sockaddr_in *late_joining(void)
{
    return late.on && late.on != 4 ? &late.addr : NULL;
}

/* Online, once the server has a new host's room: the old host is out, and
 * whoever didn't answer the claim. The game keeps no seat for them, so the
 * server needn't keep their places: they may come back at another. */
static void late_out_places(void)
{
    for (int i = 0; i < PORTS; i++)
        if (peers[i].used && peers[i].dropped && !(late.on && late.seat == i))
            rejoin_drop(i, 0);
}

/* Someone is joining, or is a player whose first frame isn't final. */
static int late_busy(void)
{
    int busy = late.on;
    for (int i = 0; i < PORTS; i++)
        busy |= peers[i].used && !peers[i].dropped && peers[i].join_frame > final_through;
    return busy;
}

static void late_welcome(void)
{
    Buf o;
    header(&o, T_WELCOME);
    p8(&o, (unsigned)late.seat);
    p8(&o, (unsigned)strlen(sim_session));
    pbytes(&o, sim_session, strlen(sim_session));
    p8(&o, 1); /* the game is under way */
    send_to(&late.addr, &o);
}

/* The header of a refusal mid-game: with the host's own port. A joiner that
 * has heard from a host that took over takes nothing from any other
 * (host_plays_as). */
static void refusal(Buf *o)
{
    netw_header(o, T_REJECT, online ? my_peer : 0, 0);
}

static void late_roster(void);

static void late_reject(const struct sockaddr_in *from, unsigned why)
{
    Buf o;
    refusal(&o);
    p8(&o, why);
    send_to(from, &o);
}

/* The join stops before the console is in (it went quiet, or the session
 * can't take it now): it hears so and goes back to its start screen. */
static void late_stop(const char *why)
{
    Buf o;
    header(&o, T_BYE);
    p8(&o, NETW_BYE_DROPPED);
    for (int r = 0; r < 3; r++)
        send_to(&late.addr, &o);
    say("player %d's join stopped: %s", late.seat + 1, why);
    free(late.blob);
    memset(&late, 0, sizeof(late));
}

/* A hello mid-game, its checks as in the lobby's: 1 answered here, 0 for
 * rejoin_refuse's answer (the game has started). */
static int late_hello(Buf *in, const struct sockaddr_in *from)
{
    unsigned n, sn;
    char build[NETW_HELLO_BUILD + 1], sim[NETS_MAX], env[40], hv[64], jv[64], rv[8];
    int seat, resuming = 0, rb = 0, players = 1;
    uint8_t proof[GDL_RESUME_BYTES];

    int repeat = late.on && same_addr(from, &late.addr);

    /* A console joining from the old host's address, or at its place, isn't
     * the old host playing on: it isn't told it was replaced. */
    if (mig.old_until_us && same_addr(from, &mig.old_addr))
        mig.old_until_us = 0;
    if (late.on && late.on != 4 &&
        (repeat ? (late.on > 1 || late.up_next) && now_us() - late.hello_us > 2000000u
                : !online && from->sin_addr.s_addr == late.addr.sin_addr.s_addr && now_us() - late.heard_us > 3000000u)) {
        /* It had its welcome long ago, so its game started again: online at
         * the same place, on a LAN from another port. */
        say("player %d's console starts its join over", late.seat + 1);
        free(late.blob);
        memset(&late, 0, sizeof(late));
        repeat = 0;
    }
    if (repeat)
        late.hello_us = now_us();
    if (!late_allowed || mode != 1 || !log_on || !blob ||
        desync_frame != UINT32_MAX || mig.on || hand.on)
        return 0;
    n = g8(in);
    if (n > NETW_HELLO_BUILD)
        n = NETW_HELLO_BUILD;
    for (unsigned k = 0; k < n; k++)
        build[k] = (char)g8(in);
    build[n] = 0;
    if (strcmp(build, GDL_NET_BUILD) != 0 && atoi(setting("GDL_NET_ANY_BUILD", "0")) == 0) {
        late_reject(from, NETW_REJECT_BUILD);
        return 1;
    }
    sn = in->left ? g8(in) : 0;
    if (sn >= sizeof(sim))
        sn = sizeof(sim) - 1;
    for (unsigned k = 0; k < sn; k++)
        sim[k] = (char)g8(in);
    sim[sn] = 0;
    if (!in->bad && strcmp(netsim_get(sim, "rollback", rv, sizeof(rv)), "1") == 0) {
        rb = atoi(netsim_get(sim, "rollback_window", rv, sizeof(rv)));
        if (rb < 1)
            rb = 4;
    }
    if (!in->bad && netsim_differs(sim_session, sim, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv))) {
        Buf o;
        char what[120];
        snprintf(what, sizeof(what), "%s=%s", env, hv);
        refusal(&o);
        p8(&o, NETW_REJECT_SETTING);
        p8(&o, (unsigned)strlen(what));
        pbytes(&o, what, strlen(what));
        send_to(from, &o);
        return 1;
    }
    if (repeat) {
        if (!late.resuming ||
            (resume_read_hello(in, proof) &&
             gdl_resume_permits(resume_token[late.seat], proof, now_us(), resume_until[late.seat], 1, 0))) {
            late_welcome(); /* the welcome was lost */
            return 1;
        }
        return 0;
    }
    if (late.on) {
        /* One at a time: no answer, so this one says hello again (every
         * 250 ms) until the one before it is in, and then takes its turn. */
        static uint64_t noted;
        if (now_us() - noted > 2000000u) {
            noted = now_us();
            say("%s wants to join too: it waits until player %d is in", addr_str(from), late.seat + 1);
        }
        return 1;
    }
    seat = late_seat_for(from);
    if (seat == 0 || (seat > 0 && first_given())) {
        int can = knows_first(from), all = seat ? 1 : knows_all();
        if (!all || (!can && all > 0 && knows_wait(from)))
            return 1; /* it says hello again */
        if (seat > 0 && !can) {
            late_reject(from, NETW_REJECT_BUILD);
            return 1;
        }
        if (seat == 0 && (!can || all < 0)) {
            static uint64_t noted;
            if (now_us() - noted > 2000000u) {
                noted = now_us();
                say("only player 1's place is free, and %s can't have another player there: an older version",
                    can ? "a console in the game" : "the one joining");
            }
            seat = -1;
        }
    }
    if (seat < 0 && online && !term && is_stand_in(from) && resume_read_hello(in, proof)) {
        int returning = (int)ntohl(from->sin_addr.s_addr) - 1;
        /* A seat of the start's or one first taken mid-game alike: its
         * player is in peers either way. */
        if (returning >= 1 && returning < PORTS &&
            gdl_resume_permits(resume_token[returning], proof, now_us(), resume_until[returning],
                               peers[returning].used && peers[returning].dropped, 0)) {
            seat = returning;
            resuming = 1;
        }
    }
    if (room_set.locked && !resuming) {
        late_reject(from, NETW_REJECT_LOCKED);
        return 1;
    }
    for (int i = 0; i < PORTS; i++)
        players += peers[i].used && !peers[i].dropped;
    if (players >= room_set.max_players) {
        late_reject(from, NETW_REJECT_FULL);
        return 1;
    }
    if (seat < 0 && online && is_stand_in(from)) {
        int i = (int)ntohl(from->sin_addr.s_addr) - 1;
        uint64_t t = now_us();
        if (i >= 1 && i < PORTS && !(peers[i].used && !peers[i].dropped) && resume_until[i] > t) {
            Buf o;
            refusal(&o);
            p8(&o, NETW_REJECT_KEPT);
            p8(&o, (unsigned)((resume_until[i] - t + 59999999u) / 60000000u));
            send_to(from, &o);
            return 1;
        }
    }
    /* No seat but the one the first host had, and a console here or there
     * that can't have another player in it. */
    if (seat < 0 && term && (!online || (is_stand_in(from) && from->sin_addr.s_addr == htonl(1)))) {
        late_reject(from, NETW_REJECT_FULL);
        return 1;
    }
    if (seat < 0)
        return 0;
    if (!resuming && late_list_n >= LATE_LIST_MAX) {
        say("%s wants to join: %d players came mid-game already, the most a session keeps", addr_str(from), late_list_n);
        return 0;
    }
    memset(&late, 0, sizeof(late));
    late.resuming = resuming;
    late.reused = !resuming && peers[seat].used;
    /* Its token, as a lobby hello's: a player who first joined mid-game can
     * take its seat back after a drop too. The seat's own from its start on
     * (late_go_now): a join that comes to nothing changes nothing. */
    if (!resuming && !resume_read_hello(in, late.token))
        memset(late.token, 0, sizeof(late.token));
    late.on = 1;
    late.seat = seat;
    late.serial = late_serial = late_serial % 255u + 1u;
    late.addr = *from;
    late.heard_us = late.began_us = late.hello_us = now_us();
    late.rollback = rb > 0;
    late.window = rb;
    say("%s joins the game under way as player %d: its characters, the saves, then the session's frames",
        addr_str(from), seat + 1);
    late_welcome();
    late_roster();
    return 1;
}

/* The host: its characters are in (or it had 15 s): into the saves here,
 * then the saves it gets put together. */
static void late_chars_done(void)
{
    static const unsigned char none[5] = {'G', 'D', 'L', 'U', 0};
    const unsigned char *u = up_got[late.seat];
    uint32_t len = late.up_chunks && late.up_next == late.up_chunks ? late.up_len : 0, at;
    const LateRecs *give[LATE_LIST_MAX + PORTS];
    unsigned char *b;
    unsigned cnt = 0;

    if (late.resuming) {
        say("player %d returns with the session's saved character history", late.seat + 1);
    } else if (late_pend_set((unsigned)late.seat, u, len) == 0) {
        say("player %d brings %u characters", late.seat + 1, (unsigned)u[4]);
    } else {
        say("player %d's characters %s; it plays without them", late.seat + 1, len ? "didn't check out" : "didn't come");
        late_pend_set((unsigned)late.seat, none, sizeof(none));
    }
    /* Everyone's who came mid-game before it, one whose first frame is set
     * but not final yet too, then its own. */
    for (int i = 0; i < late_list_n; i++)
        give[cnt++] = &late_list[i];
    for (int k = 0; k < PORTS; k++)
        if (k != late.seat && late_pend[k].u && late_pend[k].frame != LATE_NO_FRAME)
            give[cnt++] = &late_pend[k];
    if (!late.resuming && late_pend[late.seat].u)
        give[cnt++] = &late_pend[late.seat];
    at = blob_len + 1;
    for (unsigned i = 0; i < cnt; i++)
        at += LATE_ENTRY + give[i]->len;
    b = at <= LATE_MAX ? (unsigned char *)malloc(at) : NULL;
    if (!b) {
        late_stop("no memory for its saves");
        return;
    }
    memcpy(b, blob, blob_len);
    b[blob_len] = (unsigned char)cnt;
    at = blob_len + 1;
    for (unsigned i = 0; i < cnt; i++) {
        uint32_t f = give[i]->frame, l = give[i]->len;
        b[at] = (unsigned char)give[i]->seat;
        for (int k = 0; k < 4; k++) {
            b[at + 1 + k] = (unsigned char)(f >> (8 * k));
            b[at + 5 + k] = (unsigned char)(l >> (8 * k));
        }
        memcpy(b + at + LATE_ENTRY, give[i]->u, l);
        at += LATE_ENTRY + l;
    }
    late.blob = b;
    late.len = at;
    late.chunks = (at + CHUNK - 1) / CHUNK;
    late.sr_chunks = late.resuming ? 0 : (late_pend[late.seat].len + CHUNK - 1) / CHUNK;
    late.on = 2;
}

/* Every joiner in the game has its characters. */
static int late_seat_all_acked(void)
{
    for (int i = 0; i < PORTS; i++)
        if (i != late.seat && peers[i].used && !peers[i].dropped && late.sr_next[i] < late.sr_chunks)
            return 0;
    return 1;
}

/* The roster to it, every 250 ms until it plays: it knows the others for
 * the mesh, and whom to ask when this host goes ("Joining again"). Players
 * who dropped out aren't in it. The joiners in the game pass T_ROSTER by. */
static void late_roster(void)
{
    uint64_t t = now_us();
    int used[PORTS];
    struct sockaddr_in was_addr = peers[late.seat].addr;

    if (t - late.roster_us < 250000u)
        return;
    late.roster_us = t;
    for (int i = 0; i < PORTS; i++) {
        used[i] = peers[i].used;
        peers[i].used = used[i] && !peers[i].dropped;
    }
    peers[late.seat].used = 1;
    peers[late.seat].addr = late.addr;
    roster_last_us = 0;
    host_roster();
    for (int i = 0; i < PORTS; i++)
        peers[i].used = used[i];
    peers[late.seat].addr = was_addr;
}

static void late_go_now(void)
{
    Peer *p = &peers[late.seat];
    uint32_t j = final_through + delay + LATE_GO_AHEAD;

    memset(p, 0, sizeof(*p));
    p->used = 1;
    p->addr = late.addr;
    p->heard_us = p->in_us = now_us();
    p->have_through = j - 1;
    p->acked = late.has_final;
    p->join_frame = j;
    p->late_go = 1;
    p->playing = 1;
    p->chars_done = 1;
    p->rollback = late.rollback;
    p->rollback_window = late.window;
    late.j = j;
    late.on = 4;
    late.sent_us = 0;
    resume_until[late.seat] = 0; /* reclaimed: the window is used; or another player's seat now */
    if (!late.resuming) {
        late_pend[late.seat].frame = j;
        memcpy(resume_token[late.seat], late.token, sizeof(late.token));
    }
    say("player %d joins at frame %u (its game is at frame %u, final here %u; %u s since its hello)", late.seat + 1,
        (unsigned)j, (unsigned)late.frame, (unsigned)final_through,
        (unsigned)((now_us() - late.began_us) / 1000000u));
}

/* GDL_NET_LATE_END=stage (tests): this host is gone once a join is that
 * far: 1 its characters come, 2 it gets the saves, 3 it has played 100
 * frames of the log, 4 its first frame is 30 away, 5 its first frame is
 * final here. The process ends without a word, as in a crash. With
 * stage:leave the player leaves; with stage:hang it stands still for 12 s;
 * with stage:mute only the console joining hears nothing for 8 s. */
static uint64_t late_mute_us;

static void late_end_test(void)
{
    static uint32_t at;
    int stage = late_end_how[0] - '0';
    uint32_t n = (uint32_t)gdl_clock_frame();

    if (!late_end_how[0] || mode != 1)
        return;
    if (!at) {
        if (late.on != (stage < 4 ? stage : 4) || (stage == 1 && !late.up_next) || (stage == 3 && late.frame < 100))
            return;
        at = stage < 4 ? n : stage == 4 ? late.j - 30 : late.j + 1;
    }
    if (n < at)
        return;
    say("GDL_NET_LATE_END=%s: a join is at that stage", late_end_how);
    if (strstr(late_end_how, "leave"))
        leave_at = n;
    else if (strstr(late_end_how, "hang"))
        SDL_Delay(12000);
    else if (strstr(late_end_how, "mute"))
        late_mute_us = now_us() + 8000000u;
    else
        _Exit(70);
    late_end_how[0] = 0; /* once */
}

/* The host, every pass of a frame's wait and a barrier's. */
static void late_tick(void)
{
    uint64_t t = now_us();
    int relayed, per;
    Buf o;

    if (!late.on || mode != 1)
        return;
    late_end_test();
    if (t < late_mute_us)
        return;
    if (late.on == 4) {
        Peer *p = &peers[late.seat];
        if (!p->used || p->dropped || !p->late_go) {
            if (p->used && !p->dropped) {
                say("player %d is in the game", late.seat + 1);
                repick.seat = late.seat;
                repick.since_us = t;
                p->rtt_n = p->rtt_at = 0;
            }
            free(late.blob);
            memset(&late, 0, sizeof(late));
            return;
        }
        if (t - late.sent_us >= 20000u) {
            late.sent_us = t;
            header(&o, T_LATEGO);
            p32(&o, late.j);
            p8(&o, delay);
            send_to(&p->addr, &o);
        }
        return;
    }
    if (t - late.heard_us > timeout_us) {
        late_stop("nothing heard from it");
        return;
    }
    if (desync_frame != UINT32_MAX || mig.on || hand.on || !log_on) {
        late_stop("the session can't take a player now");
        return;
    }
    late_roster();
    if (late.on == 1) {
        if (!late.resuming && !(late.up_chunks && late.up_next == late.up_chunks) &&
            t - late.began_us < 15000000u)
            return;
        late_chars_done();
        if (!late.on)
            return;
    }
    relayed = online && link_relayed(late.seat);
    if (t - late.sent_us < (relayed ? 25000u : 10000u))
        return;
    late.sent_us = t;
    per = relayed ? 2 : 8;
    for (int i = 0; i < PORTS; i++) {
        Peer *p = &peers[i];
        uint32_t total = late_pend[late.seat].len;
        unsigned k = 0, most = online && link_relayed(i) ? 1u : 4u;
        if (i == late.seat || !p->used || p->dropped)
            continue;
        for (uint32_t c = late.sr_next[i]; c < late.sr_chunks && k < most; c++, k++) {
            uint32_t off = c * CHUNK, len = total - off < CHUNK ? total - off : CHUNK;
            header(&o, T_SEATRECS);
            p8(&o, (unsigned)late.seat);
            p8(&o, late.serial);
            p32(&o, total);
            p16(&o, c);
            p16(&o, late.sr_chunks);
            p16(&o, len);
            pbytes(&o, late_pend[late.seat].u + off, len);
            send_to(&p->addr, &o);
        }
    }
    if (late.on == 2) {
        if (late.blob_next < late.chunks) {
            for (uint32_t c = late.blob_next; c < late.chunks && c < late.blob_next + (uint32_t)per; c++) {
                uint32_t off = c * CHUNK, len = late.len - off < CHUNK ? late.len - off : CHUNK;
                header(&o, T_BLOB);
                p32(&o, late.len);
                p16(&o, c);
                p16(&o, late.chunks);
                p16(&o, len);
                pbytes(&o, late.blob + off, len);
                send_to(&late.addr, &o);
            }
            return;
        }
        header(&o, T_LATE);
        p8(&o, sess_start_delay);
        p8(&o, start_mask);
        p64(&o, blob_hash);
        p8(&o, gdl_net_rollback_window > 0);
        p8(&o, (unsigned)gdl_net_rollback_window);
        p8(&o, (unsigned)sess_difficulty);
        p8(&o, (unsigned)sess_mp);
        p32(&o, blob_len);
        p8(&o, late.resuming != 0);
        p8(&o, term);
        send_to(&late.addr, &o);
        return;
    }
    /* 3: the log from what it has, then the frame it joins at. */
    {
        uint32_t off = late.log_have;
        for (int k = 0; k < per && off < sess_log.n; k++) {
            uint32_t len = (uint32_t)sess_log.n - off < CHUNK ? (uint32_t)sess_log.n - off : CHUNK;
            header(&o, T_LOG);
            p32(&o, off);
            p32(&o, final_through);
            p16(&o, len);
            pbytes(&o, sess_log.b + off, len);
            send_to(&late.addr, &o);
            off += len;
        }
        if (off >= sess_log.n && late.log_have >= sess_log.n && t - late.idle_us >= 100000u) {
            late.idle_us = t;
            /* Nothing new: the host's last final frame, for its notice. */
            header(&o, T_LOG);
            p32(&o, (uint32_t)sess_log.n);
            p32(&o, final_through);
            p16(&o, 0);
            send_to(&late.addr, &o);
        }
    }
    if (late.heard_log && late.frame + LATE_GO_GAP >= final_through && late.has_final <= final_through &&
        final_through - late.has_final < RING / 2 && raise_to <= delay && late_seat_all_acked())
        late_go_now();
}

/* The host: a packet from a console not in the game. 1 if it was the one
 * joining's, or a hello it answered; 0 for rejoin_refuse. */
static int late_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from)
{
    Buf o;

    if (late.on && late_mute_us && now_us() < late_mute_us)
        return 1; /* a test */
    if (h->type == T_HELLO && h->peer == NETW_NO_PEER) {
        int removed = online ? is_stand_in(from) && links[ntohl(from->sin_addr.s_addr) - 1].known &&
                                   lobby_removed(&links[ntohl(from->sin_addr.s_addr) - 1].pub)
                             : lobby_removed(from);
        return !removed && late_hello(in, from);
    }
    if (h->type == T_KNOWS && h->peer == NETW_NO_PEER) {
        knows_heard(in, from);
        return 1;
    }
    if (!late.on || late.on == 4 || h->key != key || h->peer != (unsigned)late.seat)
        return 0;
    if (late.reused && !same_addr(from, &late.addr))
        return 0; /* the player who had the seat, still sending */
    if (late.resuming) {
        if (!same_addr(from, &late.addr))
            return 0;
        /* The old transport can still send inputs and a late BYE. Only
         * the transfer acknowledgments belong to the reclaim handshake. */
        if (h->type != T_BLOBACK && h->type != T_LOGACK)
            return 1;
    }
    late.heard_us = now_us();
    if (!same_addr(from, &late.addr)) {
        say("player %d (joining) now sends from %s (was %s)", late.seat + 1, addr_str(from), addr_str(&late.addr));
        late.addr = *from;
    }
    if (h->type == T_CHARS && late.on == 1 && !late.resuming) {
        uint32_t total = g32(in), c = g16(in), cn = g16(in), len = g16(in);
        if (!in->bad && total >= 5 && total <= UP_MAX && len <= CHUNK && len <= in->left &&
            cn == (total + CHUNK - 1) / CHUNK) {
            if (late.up_next == 0) {
                late.up_len = total;
                late.up_chunks = cn;
            }
            if (total == late.up_len && c == late.up_next && c < late.up_chunks &&
                len == (c + 1 < cn ? CHUNK : total - c * CHUNK)) {
                memcpy(up_got[late.seat] + (size_t)c * CHUNK, in->r, len);
                late.up_next++;
            }
        }
        header(&o, T_CHARSACK);
        p16(&o, late.up_next);
        send_to(&late.addr, &o);
    } else if (h->type == T_BLOBACK && late.on == 2) {
        uint32_t next = g16(in);
        if (!in->bad && next > late.blob_next && next <= late.chunks)
            late.blob_next = next;
    } else if (h->type == T_LOGACK && late.on >= 2) {
        uint32_t have = g32(in), fr = g32(in), fin = g32(in);
        if (in->bad)
            return 1;
        if (late.on == 2) {
            late.on = 3;
            say("player %d has the saves and plays the session from its start", late.seat + 1);
        }
        late.heard_log = 1;
        if (have > late.log_have && have <= sess_log.n)
            late.log_have = have;
        if (fr > late.frame)
            late.frame = fr;
        if (fin > late.has_final && fin <= final_through)
            late.has_final = fin;
    } else if (h->type == T_BYE) {
        say("player %d left while joining", late.seat + 1);
        free(late.blob);
        memset(&late, 0, sizeof(late));
    }
    return 1;
}

/* The host: joiner i has chunks of the joining player's characters. */
static void late_seat_ack(int i, Buf *in)
{
    unsigned seat = g8(in), serial = g8(in);
    uint32_t next = g16(in);
    if (!in->bad && late.on && (int)seat == late.seat && serial == late.serial && next > late.sr_next[i] &&
        next <= late.sr_chunks)
        late.sr_next[i] = next;
}

/* A joiner in the game: a player joining mid-game brings these
 * characters (T_SEATRECS); once whole they wait for its first frame. */
static struct {
    int seat;
    unsigned serial;
    uint32_t len, next, chunks;
    unsigned char b[UP_MAX];
} srx = {-1, 0, 0, 0, 0, {0}};

/* Another host counts its joins afresh (the serial). */
static void seat_recv_new_host(void)
{
    srx.seat = -1;
}

static void seat_recv(Buf *in)
{
    unsigned seat = g8(in), serial = g8(in);
    uint32_t total = g32(in), c = g16(in), cn = g16(in), len = g16(in);
    Buf o;

    if (in->bad || seat >= PORTS || (int)seat == local_port || total < 5 || total > UP_MAX ||
        len > CHUNK || len > in->left || cn != (total + CHUNK - 1) / CHUNK)
        return;
    if ((int)seat != srx.seat || serial != srx.serial) {
        srx.seat = (int)seat;
        srx.serial = serial;
        late_serial = serial; /* goes on from here if this console becomes the host */
        srx.len = total;
        srx.next = 0;
        srx.chunks = cn;
        coming = 1u << seat;
    }
    if (total == srx.len && c == srx.next && c < srx.chunks && len == (c + 1 < cn ? CHUNK : total - c * CHUNK)) {
        memcpy(srx.b + (size_t)c * CHUNK, in->r, len);
        if (++srx.next == srx.chunks) {
            if (late_pend_set(seat, srx.b, total) == 0)
                say("player %d joins the game with %u characters", seat + 1, (unsigned)srx.b[4]);
            else
                say("player %d (joining) brought characters that didn't check out", seat + 1);
        }
    }
    header(&o, T_SEATACK);
    p8(&o, seat);
    p8(&o, serial);
    p16(&o, srx.next);
    send_to(&host_addr, &o);
}

/* On the host, mid-game: a console that isn't in the game. Its T_FIND gets
 * T_HERE (so a LAN joiner says hello); its hello gets T_REJECT PLAYING,
 * and it shows "The game has already started". See ROLLBACK HOOK above. */
static void rejoin_refuse(const NetHeader *h, const struct sockaddr_in *from)
{
    static uint64_t last_note;
    Buf o;

    if (h->type == T_FIND && !online) {
        netw_header(&o, T_HERE, 0, 0);
        p8(&o, (unsigned)bits4(start_mask));
        p8(&o, PORTS);
        send_to(from, &o);
    } else if (h->type == T_HELLO && h->peer == NETW_NO_PEER &&
               (online ? is_stand_in(from) && links[ntohl(from->sin_addr.s_addr) - 1].known &&
                             lobby_removed(&links[ntohl(from->sin_addr.s_addr) - 1].pub)
                       : lobby_removed(from))) {
        refusal(&o);
        p8(&o, NETW_REJECT_REMOVED);
        send_to(from, &o);
    } else if (h->type == T_HELLO && h->peer == NETW_NO_PEER) {
        refusal(&o);
        p8(&o, NETW_REJECT_PLAYING);
        send_to(from, &o);
        if (now_us() - last_note > 2000000u) {
            last_note = now_us();
            say("%s wants to join mid-game: told the game has started (it can rejoin in the lobby)",
                addr_str(from));
        }
    }
}

/* In the host's lobby, every pass: a joiner silent for the timeout (its
 * console closed, or its link went) is let go, its place kept. */
static void rejoin_lobby_tick(void)
{
    uint64_t t = now_us();

    for (int i = 1; i < PORTS; i++) {
        Peer *p = &peers[i];
        if (!p->used || !p->heard_us || t - p->heard_us < timeout_us)
            continue;
        p->used = 0;
        rejoin_drop(i, 0);
        say("player %d left the lobby: nothing heard for %u s (%d in all)", i + 1,
            (unsigned)(timeout_us / 1000000u), 1 + peers[1].used + peers[2].used + peers[3].used);
    }
}

/* The host ends a game: where its next run goes, as a GDL_NET_THEN item
 * (net_title.c): its lobby again, online with the same room (the server
 * keeps the joiners' places: S_DROP for each, after the bye has had time
 * to pass through the room; none when every console comes straight back
 * (all_leave, a regroup): each leaves its place itself then, and an S_DROP
 * that came late would take out one already back), on a LAN with the same port and its joiners'
 * places kept (GDL_NET_KEEP_SEATS). */
static const char *rejoin_handoff(int all_leave)
{
    static char next[512];

    if (online && room_state == 1) {
        while (now_us() - last_bye_us < 250000u)
            SDL_Delay(10);
        for (int i = 0; i < PORTS && !all_leave; i++)
            if (peers[i].used && !peers[i].dropped)
                rejoin_drop(i, 0);
        /* No longer in a game: the server gives each its old place. */
        promote_want = 0;
        room_in_game = 0;
        room_resend();
        room_tick();
        snprintf(next, sizeof(next), "host-online;GDL_NET_KEEP_ROOM=%s:%u:%016llx:%u", room_code,
                 (unsigned)room_handle, (unsigned long long)room_key, room_peer);
        say("back to the lobby with room %s", room_code);
    } else {
        snprintf(next, sizeof(next), "host;GDL_NET_KEEP_SEATS=");
        for (int i = 1; i < PORTS; i++) {
            uint32_t ip = peers[i].used ? ntohl(peers[i].addr.sin_addr.s_addr) : 0;
            if (kept[i].ip && !peers[i].used)
                ip = ntohl(kept[i].ip);
            snprintf(next + strlen(next), sizeof(next) - strlen(next), "%s%u.%u.%u.%u", i > 1 ? "," : "", ip >> 24,
                     (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
        }
        say("back to the lobby on port %u", (unsigned)udp_port);
    }
    snprintf(next + strlen(next), sizeof(next) - strlen(next), ";GDL_NET_ROOM_SET=%d,%d,%d,%d,%d,%u,%u,%u,%d",
             room_set.listed, room_set.locked, room_set.max_players, room_set.difficulty, room_set.mp_mode,
             room_set.name[0], room_set.name[1], room_set.name[2], room_set.best_host);
    for (int k = 0; k < removed_n && strlen(next) + 20 < sizeof(next); k++) {
        uint32_t ip = ntohl(removed_ip[k]);
        snprintf(next + strlen(next), sizeof(next) - strlen(next), "%s%u.%u.%u.%u", k ? "," : ";GDL_NET_REMOVED=",
                 ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    }
    return next;
}

/* This console's place in the room (room_handle, room_key, room_peer) moves
 * to its new socket on the server: a keepalive from there, with its local
 * address, until it comes back. 1 done; 0 the server doesn't know the
 * place any more, or didn't answer within `us`. */
static int room_here(uint64_t us)
{
    uint64_t start;

    room_state = 1;
    key = room_key;
    memset(links, 0, sizeof(links));
    {
        /* This socket's port, from its first send (as online_room_get). */
        struct sockaddr_in me;
        socklen_t ml = sizeof(me);
        uint32_t ip;
        server_send(S_STATUS, NULL, 0, 32);
        memset(&me, 0, sizeof(me));
        getsockname(sock, (struct sockaddr *)&me, &ml);
        ip = me.sin_addr.s_addr ? ntohl(me.sin_addr.s_addr) : local_ip();
        my_local[0] = (unsigned char)(ip >> 24);
        my_local[1] = (unsigned char)(ip >> 16);
        my_local[2] = (unsigned char)(ip >> 8);
        my_local[3] = (unsigned char)ip;
        my_local[4] = (unsigned char)ntohs(me.sin_port);
        my_local[5] = (unsigned char)(ntohs(me.sin_port) >> 8);
        my_local_ok = 1;
    }
    keep_echo = 0;
    start = now_us();
    while (room_state == 1 && !keep_echo && now_us() - start < us) {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        if (now_us() - last_keepalive_us > 500000u) {
            last_keepalive_us = 0;
            online_keepalive(0);
        }
        recv_one(&in, &h, &from, 20000);
    }
    if (room_state != 1 || !keep_echo)
        return 0;
    last_keepalive_us = now_us();
    return 1;
}

/* The host's lobby, at its start: the places kept by the run before
 * (GDL_NET_KEEP_SEATS, a LAN), or (online) its room taken over again
 * (GDL_NET_KEEP_ROOM=code:handle:key): a keepalive from this new socket
 * moves the host there on the server, with its local address. 1 when the
 * room is this console's again; 0 to make a new one (it expired). */
static int rejoin_restore(void)
{
    const char *seats = room_setting("GDL_NET_KEEP_SEATS"), *keep = room_setting("GDL_NET_KEEP_ROOM");
    char code[8];
    unsigned handle, place;
    unsigned long long k;

    memset(kept, 0, sizeof(kept));
    removed_n = 0;
    for (const char *r = room_setting("GDL_NET_REMOVED"); *r && removed_n < REMOVED_MAX;) {
        struct sockaddr_in a;
        char one[24];
        size_t n = strcspn(r, ",");
        snprintf(one, sizeof(one), "%.*s", (int)(n < sizeof(one) ? n : sizeof(one) - 1), r);
        if (parse_ip(one, &a, 0) == 0 && a.sin_addr.s_addr)
            removed_ip[removed_n++] = a.sin_addr.s_addr;
        r += n + (r[n] == ',');
    }
    for (int i = 1; i < PORTS && *seats; i++) {
        struct sockaddr_in a;
        char one[24];
        size_t n = strcspn(seats, ",");
        snprintf(one, sizeof(one), "%.*s", (int)(n < sizeof(one) ? n : sizeof(one) - 1), seats);
        if (parse_ip(one, &a, 0) == 0 && a.sin_addr.s_addr) {
            kept[i].ip = a.sin_addr.s_addr;
            kept[i].until_us = now_us() + KEEP_US;
        }
        seats += n + (seats[n] == ',');
    }
    place = 0;
    if (!online || sscanf(keep, "%6[A-Z0-9]:%u:%llx:%u", code, &handle, &k, &place) < 3 || strlen(code) != 6 || !k ||
        place >= PORTS)
        return 0;
    memcpy(room_code, code, 7);
    room_handle = (uint16_t)handle;
    room_key = k;
    room_peer = place; /* its place, moved there by a takeover (S_PROMOTE) */
    host_place = place;
    if (!room_here(5000000u)) {
        say("room %s is gone from the server; making a new one", room_code);
        memset(room_code, 0, sizeof(room_code));
        room_state = 0;
        return 0;
    }
    say("back in room %s (kept)", room_code);
    return 1;
}

static unsigned lobby_busy_ms; /* GDL_NET_LOBBY_BUSY_MS (tests): each lobby pass this long, as a drawn screen is */

static int lobby_hook(void)
{
    if (lobby_busy_ms)
        SDL_Delay(lobby_busy_ms);
    return gdl_net_lobby_hook ? gdl_net_lobby_hook(&lobby) : GDL_NET_KEEP;
}

static int lobby_events(void)
{
    read_events();
    return lobby_hook();
}

static struct {
    int saved, fixed_clock, vsync;
} before;

/* In-between frames (interpolate) stay as set: they are only drawn. */
void gdl_net_configure(int m)
{
    if (!before.saved) {
        before.saved = 1;
        before.fixed_clock = gdl_config.fixed_clock;
        before.vsync = gdl_config.vsync;
    }
    gdl_config.net = m;
    if (!m) {
        gdl_config.fixed_clock = before.fixed_clock;
        if (before.vsync != gdl_config.vsync) {
            gdl_config.vsync = before.vsync;
            gdl_platform_set_vsync(gdl_config.vsync);
        }
        gdl_clock_init(gdl_config.fixed_clock);
        return;
    }
    gdl_config.fixed_clock = 1;
    if (gdl_config.vsync) {
        gdl_config.vsync = 0;
        gdl_platform_set_vsync(0);
    }
    gdl_clock_init(1);
}

/* The room's settings ----------------------------------------------------------
 *
 * docs/netplay.md, "Room settings". The host's lobby keeps them in room_set;
 * every change goes up room_serial, reaches the joiners in T_ROSTER (and
 * asks each to be ready again: a T_READY for an older serial counts as not
 * ready) and, online, the server in S_SETTINGS (sent again every second
 * until the server echoes it). The difficulty and multiplayer mode go in
 * T_START too and are the session's from then on (gdl_net_session_prefs). */
/* (room_set and the rest: at the top, with the forward declarations) */

void gdl_net_room_name(const unsigned name[3], char *out, int cap)
{
    if (out && cap > 0)
        netw_room_name(name[0], name[1], name[2], out, (size_t)cap);
}

static void room_clamp(GdlNetRoom *r)
{
    r->listed = r->listed != 0;
    r->locked = r->locked != 0;
    r->best_host = r->best_host != 0;
    if (r->max_players < 2 || r->max_players > PORTS)
        r->max_players = PORTS;
    if (r->difficulty < 0 || r->difficulty > 2)
        r->difficulty = 1;
    if (r->mp_mode < 0 || r->mp_mode > 2)
        r->mp_mode = 0;
    r->name[0] %= NETW_NAME_WORDS;
    r->name[1] %= NETW_NAME_WORDS;
    r->name[2] %= 99;
}

/* The host's own options (T:\GameOptions.opt, the game's PREFS: difficulty
 * at 0x14, multiplayer mode at 0x1C): the lobby starts from them. */
static void room_read_prefs(GdlNetRoom *r)
{
    char path[1100];
    unsigned char b[0x20];
    FILE *f = NULL;

    r->difficulty = 1;
    r->mp_mode = 0;
    for (const char *d = "Tt"; *d && !f; d++) {
        snprintf(path, sizeof(path), "%s/%c/GameOptions.opt", gdl_xapi_user_dir(), *d);
        f = fopen(path, "rb");
    }
    if (!f)
        return;
    if (fread(b, 1, sizeof(b), f) == sizeof(b)) {
        int dv = b[0x14] | b[0x15] << 8, mv = b[0x1C] | b[0x1D] << 8;
        if (dv >= 0 && dv <= 2 && !b[0x16] && !b[0x17])
            r->difficulty = dv;
        if (mv >= 0 && mv <= 2 && !b[0x1E] && !b[0x1F])
            r->mp_mode = mv;
    }
    fclose(f);
}

/* GDL_NET_ROOM_SET=listed,locked,most,difficulty,mode,word,word,number: the
 * settings a host starts its lobby with (the run before's, back from a
 * game: rejoin_handoff; or a test's). Unset: private, open, four players,
 * the host's own options and a new name. */
static void room_init(void)
{
    const char *v = room_setting("GDL_NET_ROOM_SET");
    int f[9];
    uint64_t k = make_key();

    memset(&room_set, 0, sizeof(room_set));
    room_set.max_players = PORTS;
    room_read_prefs(&room_set);
    room_set.name[0] = (unsigned)(k & 0xFFFF);
    room_set.name[1] = (unsigned)((k >> 16) & 0xFFFF);
    room_set.name[2] = (unsigned)((k >> 32) & 0xFF);
    f[8] = atoi(setting("GDL_NET_BEST_HOST", "0")); /* tests: Best connection hosts on from the start */
    if (sscanf(v, "%d,%d,%d,%d,%d,%d,%d,%d,%d", &f[0], &f[1], &f[2], &f[3], &f[4], &f[5], &f[6], &f[7], &f[8]) >= 8) {
        room_set.listed = f[0];
        room_set.locked = f[1];
        room_set.max_players = f[2];
        room_set.difficulty = f[3];
        room_set.mp_mode = f[4];
        room_set.name[0] = (unsigned)f[5];
        room_set.name[1] = (unsigned)f[6];
        room_set.name[2] = (unsigned)f[7];
    }
    room_set.best_host = f[8] != 0;
    room_clamp(&room_set);
    if (!online)
        room_set.listed = 0;
    room_serial = 0;
    promote_want = 0;
    room_in_game = 0;
    room_server_sent = 0;
    room_server_us = 0;
    room_echo = 0;
    lobby.room = room_set;
    lobby.room_known = 1;
}

static void room_say(const char *what)
{
    char name[GDL_NET_ROOM_NAME_MAX];
    static const char *const diff[3] = {"easy", "medium", "hard"};
    static const char *const mp[3] = {"shots pass through players", "shots stun players", "shots hurt players"};
    gdl_net_room_name(room_set.name, name, sizeof(name));
    say("%s: %s, %s, up to %d players, %s, %s%s", what, online ? room_set.listed ? "listed" : "code only" : "LAN",
        room_set.locked ? "closed to new players" : "open", room_set.max_players, diff[room_set.difficulty],
        mp[room_set.mp_mode], room_set.best_host ? ", best connection hosts" : "");
    if (online && room_set.listed)
        say("room name \"%s\"", name);
}

/* Online, the host: the settings to the server, until it echoes them (one
 * a second, ten at most: a server from before them never answers). A console
 * that has just taken over (promote_begin) waits for the server's word that
 * the room is its own: it knows neither the room's settings nor that it is
 * in a game before that (S_PROMOTE), and the server, had these passed the
 * PROMOTE on the way, would believe the game over and give the next newcomer
 * the old host's place, where the game turns it away. */
static void room_tick(void)
{
    unsigned char b[32];
    uint64_t t = now_us();

    if (!online || mode != 1 || room_state != 1 || promote_want || room_echo || room_server_sent >= 10 ||
        (room_server_us && t - room_server_us < 1000000u))
        return;
    b[0] = (unsigned char)room_handle;
    b[1] = (unsigned char)(room_handle >> 8);
    for (int i = 0; i < 8; i++)
        b[2 + i] = (unsigned char)(room_key >> (8 * i));
    b[10] = (unsigned char)((room_set.listed ? S_FLAG_PUBLIC : 0) | (room_set.locked ? S_FLAG_LOCKED : 0) |
                            (room_in_game ? S_FLAG_IN_GAME : 0) | S_FLAG_TAKES_NEW);
    b[11] = (unsigned char)room_set.max_players;
    b[12] = (unsigned char)room_set.difficulty;
    b[13] = (unsigned char)room_set.mp_mode;
    b[14] = (unsigned char)room_set.name[0];
    b[15] = (unsigned char)(room_set.name[0] >> 8);
    b[16] = (unsigned char)room_set.name[1];
    b[17] = (unsigned char)(room_set.name[1] >> 8);
    b[18] = (unsigned char)room_set.name[2];
    b[19] = (unsigned char)srv_rtt_ms(); /* after the name (server/proto.go) */
    b[20] = (unsigned char)(srv_rtt_ms() >> 8);
    server_send(S_SETTINGS, b, 21, 32);
    room_server_sent++;
    room_server_us = t;
}

/* The server hears the settings again (a change, or the game started). */
static void room_resend(void)
{
    room_echo = 0;
    room_server_sent = 0;
    room_server_us = 0;
}

void gdl_net_lobby_set(const GdlNetRoom *r)
{
    GdlNetRoom n;

    if (mode != 1 || !r)
        return;
    n = *r;
    room_clamp(&n);
    if (!online)
        n.listed = 0;
    if (!memcmp(&n, &room_set, sizeof(n)))
        return;
    room_set = n;
    room_serial = (room_serial + 1) & 0xFF;
    lobby.room = room_set;
    /* Everyone agreed to the old settings: ready again for these. */
    for (int i = 1; i < PORTS; i++)
        peers[i].ready = 0;
    room_resend();
    room_say("room settings");
}

void gdl_net_session_prefs(int *difficulty, int *mp_mode)
{
    static int told;
    if (!active)
        return;
    if (difficulty && sess_difficulty >= 0 && sess_difficulty <= 2)
        *difficulty = sess_difficulty;
    if (mp_mode && sess_mp >= 0 && sess_mp <= 2)
        *mp_mode = sess_mp;
    if (!told++ && sess_difficulty >= 0)
        say("the session's options: difficulty %d, multiplayer mode %d", sess_difficulty, sess_mp);
}

/* T_ROSTER's tail and T_READY's serial (net_wire.h, NETW_ROOM_BYTES). */
static void room_put(Buf *o)
{
    p8(o, room_serial);
    p8(o, (unsigned)((room_set.listed ? 1 : 0) | (room_set.locked ? 2 : 0) | (room_set.best_host ? 4 : 0)));
    p8(o, (unsigned)room_set.max_players);
    p8(o, (unsigned)room_set.difficulty);
    p8(o, (unsigned)room_set.mp_mode);
    p16(o, room_set.name[0]);
    p16(o, room_set.name[1]);
    p8(o, room_set.name[2]);
}

/* A joiner: the host's settings from a T_ROSTER. A change after this
 * console marked itself ready asks it again (the player's choice), or, with
 * no lobby screen (tests), it stays ready for the new ones. */
static void room_get(Buf *in)
{
    GdlNetRoom r;
    unsigned serial, flags;

    if (in->left < NETW_ROOM_BYTES)
        return;
    serial = g8(in);
    flags = g8(in);
    r.listed = (flags & 1) != 0;
    r.locked = (flags & 2) != 0;
    r.best_host = (flags & 4) != 0;
    r.max_players = (int)g8(in);
    r.difficulty = (int)g8(in);
    r.mp_mode = (int)g8(in);
    r.name[0] = g16(in);
    r.name[1] = g16(in);
    r.name[2] = g8(in);
    if (in->bad)
        return;
    room_clamp(&r);
    if (room_serial_known && serial != room_serial) {
        say("the host changed the room's settings");
        if (gdl_net_lobby_hook && ready_here) {
            ready_here = 0;
            lobby.room_changed = 1;
        }
    }
    room_serial = serial;
    room_serial_known = 1;
    lobby.room = r;
    lobby.room_known = 1;
}

/* The lobby -------------------------------------------------------------------- */

static int players_now(void)
{
    int n = 1;
    for (int i = 1; i < PORTS; i++)
        n += peers[i].used;
    return n;
}

/* START on this console's pad, pressed and let go. */
static int start_pressed(void)
{
    static int was;
    GdlNetPad p;
    int down;

    gdl_pad_local_state(&p);
    down = (p.buttons & 0x0010) != 0; /* XINPUT_GAMEPAD_START */
    if (was && !down) {
        was = 0;
        return 1;
    }
    was = down;
    return 0;
}

static void begin_session(void)
{
    netlog_free(&sess_log);
    netlog_init(&sess_log, 0);
    log_on = 1;
    log_off_why = NULL;
    inputs_written = 0;
    dumped_at = UINT32_MAX;
    dumps_written = 0;
    {
        /* Frame 0 carries what a console catching up needs before it: the
         * session's sim settings and its difficulty and multiplayer mode. */
        unsigned char ev[NETS_MAX + 3];
        size_t sl = strlen(sim_session);
        ev[0] = (unsigned char)sl;
        memcpy(ev + 1, sim_session, sl);
        ev[1 + sl] = (unsigned char)(sess_difficulty & 0xFF);
        ev[2 + sl] = (unsigned char)(sess_mp & 0xFF);
        netlog_event(&sess_log, NETLOG_EV_START, ev, (unsigned)(sl + 3));
    }
    sess_start_delay = delay;
    memset(merged, 0, sizeof(merged));
    for (uint32_t f = 0; f <= delay; f++) {
        Merged *m = slot(f);
        m->frame = f;
        m->final = 1;
        m->mask = start_mask;
    }
    final_through = delay;
    own_through = delay;
    input_through = delay;
    host_acked = delay;
    for (int i = 1; i < PORTS; i++) {
        peers[i].have_through = delay;
        peers[i].acked = delay;
        peers[i].heard_us = now_us();
    }
    host_heard_us = final_us = now_us();
    went_known = 0;
    coming = 0;
    first_host_addr = host_addr;
    term = 0; /* host_port: the lobby's (host_plays_as) */
    late_in_next = 0;
    late_in_mask = start_mask;
    mesh_begin();
    deadline_us = now_us();
    gdl_clock_set_frame_us(FRAME_US);
#ifdef _WIN32
    {
        /* The hold's short waits need the 1 ms timer SDL asks for, and
         * Windows 11 drops it while the window is hidden, covered or
         * minimised: the waits then end up to 15.6 ms late and the held
         * frame (GDL_INTERPOLATE) went out at the hold's end, next to the
         * frame after. Keep it whatever the window. */
        PROCESS_POWER_THROTTLING_STATE st;
        memset(&st, 0, sizeof(st));
        st.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
        st.ControlMask = PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
        st.StateMask = 0;
        SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &st, sizeof(st));
    }
#endif
    active = 1;
    atexit(bye);
}

/* The pings ------------------------------------------------------------------ */

/* A joiner's round trip: the 90th percentile of its last pings, in us;
 * UINT32_MAX for none yet. */
static uint32_t peer_p90(const Peer *p)
{
    uint32_t s[PINGS];
    unsigned n = p->rtt_n;

    if (!n)
        return UINT32_MAX;
    {
        /* The exact samples alone, when there are enough of them. */
        unsigned c = 0;
        for (unsigned k = 0; k < n; k++)
            if (p->rtt_clean[k])
                s[c++] = p->rtt[k];
        if (c >= PINGS / 2)
            n = c;
        else
            memcpy(s, p->rtt, n * sizeof(s[0]));
    }
    for (unsigned a = 1; a < n; a++)
        for (unsigned b = a; b > 0 && s[b - 1] > s[b]; b--) {
            uint32_t x = s[b];
            s[b] = s[b - 1];
            s[b - 1] = x;
        }
    return s[(n * 9 + 9) / 10 - 1];
}

/* A press must reach the host and the merged pads come back before the
 * frame it is played on: the round trip and 10 ms to spare, in 34 ms
 * frames, rounded up, and one frame more for the frame's own hold. */
static unsigned delay_for(uint32_t rtt_us)
{
    unsigned d = (unsigned)(((uint64_t)rtt_us + 10000u + FRAME_US - 1) / FRAME_US) + 1;
    return d < DELAY_MIN ? DELAY_MIN : d > DELAY_MAX ? DELAY_MAX : d;
}

/* The delay for a round trip with rollback's window (0: lockstep). The
 * window can run ahead of the final pads for `window` frames, so the delay
 * must cover the rest of the round trip, or frames wait (`reach`). Past that
 * the delay is a trade: each frame of it is 34 ms more between a press and
 * its move, and each frame of the round trip it leaves to rollback is a
 * frame a remote player's press may come late, the game put back and run
 * again (a correction: a character slides into place). So the delay also
 * covers all of the round trip but the last `cover` frames, up to
 * ROLLBACK_DELAY_CALM, and rollback the rest: a joiner sees the host's
 * press a round trip after it (it comes with the merged pads), so on a
 * steady link a correction goes back at most `cover` frames. Up to 92 ms
 * gives 2, 126 ms 3, more 4 (docs/rollback.md, "Input delay"). */
#define ROLLBACK_COVER 2u      /* GDL_NET_ROLLBACK_COVER: frames of the round trip left to rollback */
#define ROLLBACK_DELAY_CALM 4u /* the most the delay goes to for fewer corrections alone */
static unsigned rollback_cover = ROLLBACK_COVER;

static unsigned delay_pick(uint32_t rtt_us, int window)
{
    unsigned d = delay_for(rtt_us), reach, calm;

    if (window <= 0)
        return d;
    reach = d > (unsigned)window + ROLLBACK_DELAY_MIN ? d - (unsigned)window : ROLLBACK_DELAY_MIN;
    calm = d > rollback_cover + ROLLBACK_DELAY_MIN ? d - rollback_cover : ROLLBACK_DELAY_MIN;
    if (calm > ROLLBACK_DELAY_CALM)
        calm = ROLLBACK_DELAY_CALM;
    return calm > reach ? calm : reach;
}

/* The host's lobby: the window the session would have if it started now
 * (the smallest of every console's; 0 lockstep). */
static int lobby_window(void)
{
    int w = rollback_want;
    if (host_rollback_state(NULL) != 1)
        return 0;
    for (int k = 1; k < PORTS; k++)
        if (peers[k].used && peers[k].rollback && peers[k].rollback_window < w)
            w = peers[k].rollback_window;
    return w;
}

/* The delay from the pings so far (the worst joiner's), or the set one; 0
 * when none is known yet. */
static unsigned delay_now(void)
{
    uint32_t worst = 0;
    int any = 0;

    if (!delay_auto)
        return delay;
    for (int i = 1; i < PORTS; i++) {
        uint32_t q = peers[i].used ? peer_p90(&peers[i]) : UINT32_MAX;
        if (q != UINT32_MAX) {
            any = 1;
            if (q > worst)
                worst = q;
        }
    }
    return any ? delay_pick(worst, lobby_window()) : 0;
}

/* In the lobby, every PING_EVERY_US: a ping to each joiner (it answers
 * T_PONG), carrying what the host has for it so far, so its own lobby
 * shows the same. Online, a link that changed its path starts its count
 * again: the delay is for the path the game will use. */
/* A joiner's loss in %: of its pings sent between 1 and 6 s ago (the
 * newer ones may still be on their way), the share whose pong never came;
 * -1 with fewer than 10 to count. */
static int peer_loss(const Peer *p)
{
    uint64_t t = now_us();
    unsigned n = 0, lost = 0;

    for (int k = 0; k < 64; k++) {
        uint64_t s = p->ping_sent[k];
        if (!s || t - s < 1000000u || t - s > 6000000u)
            continue;
        n++;
        lost += !p->ping_back[k];
    }
    return n < 10 ? -1 : (int)((lost * 100 + n / 2) / n);
}

static void host_ping(void)
{
    uint64_t t = now_us();

    for (int i = 1; i < PORTS; i++) {
        Peer *p = &peers[i];
        uint32_t q;
        Buf o;
        if (!p->used)
            continue;
        if (online && links[i].path != p->rtt_path) {
            p->rtt_path = links[i].path;
            p->rtt_n = p->rtt_at = 0;
        }
        q = peer_p90(p);
        lobby.ping[i] = q == UINT32_MAX ? -1 : (int)((q + 500) / 1000);
        lobby.loss[i] = peer_loss(p);
        if (t - p->last_ping < PING_EVERY_US)
            continue;
        p->last_ping = t;
        header(&o, T_PING);
        p32(&o, ++p->ping_seq);
        p->ping_sent[p->ping_seq % 64] = t;
        p->ping_back[p->ping_seq % 64] = 0;
        p64(&o, t);
        p16(&o, q == UINT32_MAX ? 0xFFFFu : q / 1000 > 0xFFFE ? 0xFFFEu : (unsigned)((q + 500) / 1000));
        p8(&o, delay_now());
        send_to(&p->addr, &o);
    }
    lobby.delay = (int)delay_now();
}

/* A pong: the round trip, less what is known of the time the ping waited
 * in the joiner's socket (it says, in the pong) and the pong in this one's,
 * while either console was busy drawing its lobby (netw_ping_sample: exact,
 * halved, or dropped after a stall). */
static void host_pong(Peer *p, Buf *in)
{
    uint64_t t = now_us(), sent, held;
    uint32_t rtt;
    int clean;

    {
        uint32_t seq = g32(in);
        if (!in->bad && p->ping_seq - seq < 64)
            p->ping_back[seq % 64] = 1;
    }
    sent = g64(in);
    held = hold_us;
    if (in->left >= 4)
        held += g32(in); /* the joiner's */
    if (in->bad || sent > t || t - sent > 5000000u)
        return;
    rtt = netw_ping_sample(t - sent, held, &clean);
    if (rtt == UINT32_MAX)
        return;
    p->rtt_clean[p->rtt_at] = (uint8_t)clean;
    p->rtt[p->rtt_at] = rtt;
    p->rtt_at = (p->rtt_at + 1) % PINGS;
    if (p->rtt_n < PINGS)
        p->rtt_n++;
}

/* Every joiner has its pings (on its final path, online), or has had
 * PING_WAIT_US to get them. */
static int pings_ready(void)
{
    uint64_t t = now_us();

    if (!delay_auto)
        return 1;
    for (int i = 1; i < PORTS; i++) {
        const Peer *p = &peers[i];
        if (!p->used || t - p->in_us > PING_WAIT_US)
            continue;
        if (p->rtt_n < PINGS || (online && links[i].path == GDL_NET_PATH_TRYING))
            return 0;
    }
    return 1;
}

/* At the start: the delay for the slowest joiner's round trip. */
static void choose_delay(void)
{
    uint32_t worst = 0;
    int who = 0;

    for (int i = 1; i < PORTS; i++) {
        uint32_t q;
        if (!peers[i].used)
            continue;
        q = peer_p90(&peers[i]);
        if (q == UINT32_MAX) {
            say("player %d: no ping came back; counted as %u ms", i + 1, (unsigned)(NO_PING_US / 1000));
            q = NO_PING_US;
        } else {
            unsigned exact = 0;
            for (unsigned k = 0; k < peers[i].rtt_n; k++)
                exact += peers[i].rtt_clean[k];
            say("player %d: round trip %u.%u ms (90th percentile of %u pings, %u read at once%s)", i + 1,
                (unsigned)(q / 1000), (unsigned)(q % 1000 / 100), peers[i].rtt_n, exact,
                !online ? "" : links[i].path == GDL_NET_PATH_DIRECT ? ", direct" : ", through the server");
        }
        if (q >= worst) {
            worst = q;
            who = i;
        }
    }
    ss.rtt_us = worst == NO_PING_US ? 0 : worst;
    if (delay_auto && gdl_net_rollback_window > 0) {
        /* Rollback: the delay covers the round trip but the last
         * `rollback_cover` frames (and what the window can't), at least
         * ROLLBACK_DELAY_MIN frames (delay_pick). */
        delay = delay_pick(worst, gdl_net_rollback_window);
        say("delay %u frames with rollback's %d-frame window, %u left to rollback (the slowest round trip, player "
            "%d's, %u ms)",
            delay, gdl_net_rollback_window, rollback_cover, who + 1, (unsigned)((worst + 500) / 1000));
    } else if (delay_auto) {
        delay = delay_for(worst);
        say("delay %u frames, from the pings (the slowest round trip, player %d's, %u ms)", delay, who + 1,
            (unsigned)((worst + 500) / 1000));
    } else {
        say("delay %u frames, as [net] delay sets", delay);
    }
    /* auto: a delay from the pings may go up to two frames more (at least
     * to 4) if frames keep waiting; one that is set stays. */
    if (gdl_net_rollback_window > 0 && raise_setting < 0)
        /* Rollback: the window covers late pads, but a round trip that
         * stays past the delay and the window stalls frame after frame:
         * then the delay goes up a frame at a time (raise_check). */
        raise_max = delay_auto ? DELAY_MAX : 0;
    else if (raise_setting < 0)
        raise_max = delay_auto ? (delay + 2 > 4 ? delay + 2 : 4) : 0;
    else
        raise_max = (unsigned)raise_setting;
    if (raise_max > DELAY_MAX)
        raise_max = DELAY_MAX;
    if (raise_max > delay)
        say("the delay may go up to %u frames if frames keep waiting for pads", raise_max);
    lobby.delay = (int)delay;
}

/* A lobby joiner by its address: before the welcome it has no port. */
static int peer_at(const struct sockaddr_in *a)
{
    for (int i = 1; i < PORTS; i++)
        if (peers[i].used && same_addr(&peers[i].addr, a))
            return i;
    return -1;
}

static int host_lobby(int want)
{
    uint64_t last_note = 0, started_at = 0;
    int sending = 0, start_wanted = 0, ping_note = 0, ready_note = 0, chars_note = 0;

    my_peer = 0;
    host_port = 0;
    local_port = 0; /* a join before this may have left its own */
    memset(lobby.mesh_ping, 0xFF, sizeof(lobby.mesh_ping));
    sim_start();
    memcpy(sim_session, sim_here, sizeof(sim_session));
    host_lobbies++;
    room_init();
    say("sim settings (the session's, every console's): %s", sim_session);
    if (online) {
        int r;
        lobby.mode = 1;
        lobby.stage = GDL_NET_LOOKING;
        lobby.you = 1;
        lobby.online = 1;
        r = rejoin_restore() ? 0 : online_room_get();
        if (r)
            return r;
        snprintf(lobby.code, sizeof(lobby.code), "%s", room_code);
        snprintf(lobby.where, sizeof(lobby.where), "%s", room_code);
        lobby.stage = GDL_NET_WAITING;
        room_say("room settings");
        say("hosting online: room code %s (protocol %u); %s", room_code, (unsigned)NETW_PROTO,
            want > 1 ? "starting when everyone is in" : "press START to begin once the others are in");
        if (want > 1)
            say("waiting for %d players in all", want);
    } else {
        uint32_t ip = local_ip();
        rejoin_restore();
        key = make_key();
        say("hosting on %u.%u.%u.%u port %u (protocol %u); %s", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255,
            ip & 255, (unsigned)udp_port, (unsigned)NETW_PROTO,
            want > 1 ? "starting when everyone is in" : "press START to begin once the others are in");
        if (want > 1)
            say("waiting for %d players in all", want);
        lobby.mode = 1;
        lobby.stage = GDL_NET_WAITING;
        lobby.you = 1;
        snprintf(lobby.where, sizeof(lobby.where), "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255,
                 ip & 255);
        if (udp_port != DEFAULT_PORT)
            snprintf(lobby.where + strlen(lobby.where), sizeof(lobby.where) - strlen(lobby.where), ":%u",
                     (unsigned)udp_port);
        room_say("room settings");
    }
    for (;;) {
        Buf in, o;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t = now_us();
        int r = recv_one(&in, &h, &from, 5000);

        online_keepalive(0);
        punch_tick();
        room_tick();
        if (r == -1)
            host_other(&h, &from);
        if (r == 1) {
            int type = (int)h.type, i = peer_of(&h, &from);
            if (i < 0 && h.key == 0)
                i = peer_at(&from);
            if (i > 0)
                peers[i].heard_us = t;
            if (type == T_FIND && !sending) {
                netw_header(&o, T_HERE, 0, 0);
                p8(&o, (unsigned)players_now());
                p8(&o, PORTS);
                send_to(&from, &o);
            } else if (type == T_HELLO && sending && i > 0) {
                /* Its welcome was lost and the start began: welcome it
                 * again, so it takes the saves. */
                header(&o, T_WELCOME);
                p8(&o, (unsigned)i);
                p8(&o, (unsigned)strlen(sim_session));
                pbytes(&o, sim_session, strlen(sim_session));
                send_to(&from, &o);
            } else if (type == T_HELLO && !sending) {
                int join_rb = 0, fresh = i < 0;
                unsigned n = g8(&in);
                char build[NETW_HELLO_BUILD + 1];
                const char *any = setting("GDL_NET_ANY_BUILD", "0");
                if (n > NETW_HELLO_BUILD)
                    n = NETW_HELLO_BUILD;
                for (unsigned k = 0; k < n; k++)
                    build[k] = (char)g8(&in);
                build[n] = 0;
                plain(build);
                if (strcmp(build, GDL_NET_BUILD) != 0 && atoi(any) == 0) {
                    netw_header(&o, T_REJECT, 0, 0);
                    p8(&o, NETW_REJECT_BUILD);
                    send_to(&from, &o);
                    if (t - last_note > 2000000u)
                        say("%s has build %s, this console %s: not let in (both need the same build)",
                            addr_str(&from), build, GDL_NET_BUILD);
                    last_note = t;
                    continue;
                }
                {
                    /* The joiner's sim settings (net_sim.h): one that
                     * must match and doesn't keeps it out, named. */
                    char sim[NETS_MAX], env[40], hv[64], jv[64];
                    unsigned sn = in.left ? g8(&in) : 0;
                    if (sn >= sizeof(sim))
                        sn = sizeof(sim) - 1;
                    for (unsigned k = 0; k < sn; k++)
                        sim[k] = (char)g8(&in);
                    sim[sn] = 0;
                    plain(sim);
                    {
                        /* Rollback is agreed, not matched: one console
                         * without it (a Switch, an older build) puts the
                         * session in lockstep (host_rollback_state). */
                        char rv[8];
                        join_rb = !in.bad && strcmp(netsim_get(sim, "rollback", rv, sizeof(rv)), "1") == 0;
                        if (join_rb) {
                            join_rb = atoi(netsim_get(sim, "rollback_window", rv, sizeof(rv)));
                            if (join_rb < 1)
                                join_rb = 4;
                        }
                    }
                    if (!in.bad && netsim_differs(sim_session, sim, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv))) {
                        char what[120];
                        snprintf(what, sizeof(what), "%s=%s", env, hv);
                        netw_header(&o, T_REJECT, 0, 0);
                        p8(&o, NETW_REJECT_SETTING);
                        p8(&o, (unsigned)strlen(what));
                        pbytes(&o, what, strlen(what));
                        send_to(&from, &o);
                        if (t - last_note > 2000000u)
                            say("%s has %s=%s, this console %s: not let in (the game would differ)", addr_str(&from),
                                env, jv, hv);
                        last_note = t;
                        continue;
                    }
                }
                if (i < 0 && !online && lobby_removed(&from)) {
                    netw_header(&o, T_REJECT, 0, 0);
                    p8(&o, NETW_REJECT_REMOVED);
                    send_to(&from, &o);
                    continue;
                }
                if (i < 0 && players_now() >= room_set.max_players) {
                    netw_header(&o, T_REJECT, 0, 0);
                    p8(&o, NETW_REJECT_FULL);
                    send_to(&from, &o);
                    continue;
                }
                if (i < 0 && room_set.locked && !online) {
                    /* Closed: only a joiner whose place is kept comes back
                     * (online the server keeps the places and says so). */
                    uint64_t now_t = now_us();
                    int back = 0;
                    for (int k = 1; k < PORTS; k++)
                        if (!peers[k].used && kept[k].ip == from.sin_addr.s_addr && now_t < kept[k].until_us)
                            back = 1;
                    if (!back) {
                        netw_header(&o, T_REJECT, 0, 0);
                        p8(&o, NETW_REJECT_LOCKED);
                        send_to(&from, &o);
                        continue;
                    }
                }
                if (i < 0 && online) {
                    /* The server's place for it is its port. */
                    i = (int)ntohl(from.sin_addr.s_addr) - 1;
                    if (i < 1 || i >= PORTS || peers[i].used)
                        continue;
                    /* An address the host removed (the server's JOINED
                     * gave it): refused here too. */
                    if (links[i].known && lobby_removed(&links[i].pub)) {
                        netw_header(&o, T_REJECT, 0, 0);
                        p8(&o, NETW_REJECT_REMOVED);
                        send_to(&from, &o);
                        continue;
                    }
                    memset(&peers[i], 0, sizeof(peers[i]));
                    peers[i].used = 1;
                    peers[i].addr = from;
                    peers[i].in_us = peers[i].heard_us = now_us();
                    say("player %d joined through the server (%d in all)", i + 1, players_now());
                }
                if (i < 0) {
                    i = rejoin_seat(&from);
                    if (i < 0) {
                        netw_header(&o, T_REJECT, 0, 0);
                        p8(&o, NETW_REJECT_FULL);
                        send_to(&from, &o);
                        continue;
                    }
                    memset(&peers[i], 0, sizeof(peers[i]));
                    peers[i].used = 1;
                    peers[i].addr = from;
                    peers[i].in_us = peers[i].heard_us = now_us();
                    say("player %d joined from %s (%d in all)%s", i + 1, addr_str(&from), players_now(),
                        kept[i].ip == from.sin_addr.s_addr ? ", back in its place" : "");
                }
                {
                    /* Every hello sets the place's token, not only the
                     * first: online, a new console can take over a stand-in
                     * address of a place still in use, and the old
                     * occupant's token must not carry over to it. A repeat
                     * from the same console presents the same token. */
                    uint8_t got[GDL_RESUME_BYTES];
                    memset(got, 0, sizeof got);
                    if (online && !resume_read_hello(&in, got))
                        memset(got, 0, sizeof got);
                    if (gdl_resume_hello_replaces(resume_token[i], got, fresh)) {
                        resume_until[i] = 0;
                        memcpy(resume_token[i], got, sizeof got);
                    }
                }
                peers[i].rollback = join_rb > 0;
                peers[i].rollback_window = join_rb;
                /* The welcome carries the session key in its header. */
                header(&o, T_WELCOME);
                p8(&o, (unsigned)i);
                p8(&o, (unsigned)strlen(sim_session));
                pbytes(&o, sim_session, strlen(sim_session));
                send_to(&from, &o);
            } else if (type == T_BYE && i > 0 && !sending) {
                peers[i].used = 0;
                rejoin_drop(i, 0);
                say("player %d left the lobby (%d in all)", i + 1, players_now());
            } else if (type == T_PONG && i > 0 && h.key == key) {
                host_pong(&peers[i], &in);
            } else if (type == T_READY && i > 0 && h.key == key && !sending) {
                int r = g8(&in) != 0;
                /* Ready for settings the host has since changed: not ready. */
                if (in.left && g8(&in) != room_serial)
                    r = 0;
                /* Its round trips to the other joiners (the mesh). */
                if (in.left >= NETW_READY_MESH_BYTES) {
                    for (int k = 0; k < PORTS; k++) {
                        unsigned ms = g16(&in);
                        peers[i].mesh_ms[k] = mesh_ms_read(ms);
                    }
                    peers[i].mesh_heard = !in.bad;
                }
                if (!in.bad && r != peers[i].ready) {
                    peers[i].ready = r;
                    say("player %d is %s", i + 1, r ? "ready" : "not ready");
                }
            } else if (type == T_CHARS && i > 0 && h.key == key && !sending) {
                Peer *p = &peers[i];
                uint32_t total = g32(&in), c = g16(&in), cn = g16(&in), len = g16(&in);
                if (!in.bad && !p->chars_done && total >= 5 && total <= UP_MAX && len <= CHUNK &&
                    len <= in.left && cn == (total + CHUNK - 1) / CHUNK) {
                    if (p->up_next == 0) {
                        p->up_len = total;
                        p->up_chunks = cn;
                    }
                    /* In order, each chunk whole: CHUNK bytes but the last. */
                    if (total == p->up_len && c == p->up_next && c < p->up_chunks &&
                        len == (c + 1 < cn ? CHUNK : total - c * CHUNK)) {
                        memcpy(up_got[i] + (size_t)c * CHUNK, in.r, len);
                        if (++p->up_next == p->up_chunks)
                            host_chars_done(i);
                    }
                }
                header(&o, T_CHARSACK);
                p16(&o, p->up_next);
                send_to(&p->addr, &o);
            } else if (type == T_BLOBACK && i > 0 && h.key == key) {
                uint32_t next = g16(&in);
                if (!in.bad && next > peers[i].blob_next && next <= blob_chunks)
                    peers[i].blob_next = next;
            } else if (type == T_INPUT && i > 0 && sending && h.key == key) {
                /* It has the start and is playing already. */
                peers[i].playing = 1;
            }
        }
        t = now_us();
        lobby.players = players_now();
        if (online && room_state != 1) {
            say("the room is gone from the server; netplay off");
            refuse(REFUSED_MY_ROOM_GONE);
            return -1;
        }
        if (!sending) {
            int hk, off = 0, rs = host_rollback_state(&off);
            if (rs != lobby.rollback) {
                if (rs == 2)
                    say("player %d's console has rollback off (a Switch, or another build's settings): the "
                        "session will run in lockstep", off + 1);
                else if (rs == 1 && lobby.rollback == 2)
                    say("every console has rollback on again: the session will run with rollback");
                lobby.rollback = rs;
            }
            rejoin_lobby_tick();
            host_ping();
            host_roster();
            read_events();
            hk = lobby_hook();
            if (kick_player >= 2 && kick_player <= PORTS && peers[kick_player - 1].used &&
                t - peers[kick_player - 1].in_us > kick_after_us) {
                remove_req = kick_player - 1;
                kick_player = 0;
            }
            if (remove_req) {
                host_remove(remove_req);
                remove_req = 0;
                lobby.players = players_now();
                /* A count to start at (GDL_NET_PLAYERS) no longer counts
                 * the removed player. */
                if (want > 2)
                    want--;
            }
            if (hk == GDL_NET_CANCEL) {
                header(&o, T_BYE);
                p8(&o, NETW_BYE_HOST_ENDED);
                for (int i = 1; i < PORTS; i++)
                    if (peers[i].used)
                        send_to(&peers[i].addr, &o);
                return 1;
            }
            if ((want > 1 && players_now() >= want) ||
                (want <= 1 && players_now() > 1 &&
                 (gdl_net_lobby_hook ? hk == GDL_NET_BEGIN : start_pressed())))
                start_wanted = 1;
            if (players_now() < (want > 1 ? want : 2))
                start_wanted = 0;
            /* Every joiner ready first (one may take it back). */
            if (start_wanted && !host_ready_all()) {
                if (!ready_note) {
                    char who[32] = "";
                    for (int k = 1; k < PORTS; k++)
                        if (peers[k].used && !peers[k].ready)
                            snprintf(who + strlen(who), sizeof(who) - strlen(who), "%s%d", who[0] ? ", " : "", k + 1);
                    say("waiting for player %s to be ready", who);
                    ready_note = 1;
                }
                if (want <= 1)
                    start_wanted = 0; /* Start pressed too early: press it again */
                continue;
            }
            ready_note = 0;
            /* The start waits for every joiner's pings (a few seconds at
             * most), for the delay. */
            if (start_wanted && !pings_ready()) {
                if (!ping_note) {
                    say("measuring each player's round trip for the delay");
                    ping_note = 1;
                }
                continue;
            }
            /* And for every joiner's own characters. */
            if (start_wanted && !chars_ready()) {
                if (!chars_note) {
                    say("waiting for the players' characters");
                    chars_note = 1;
                }
                continue;
            }
            chars_note = 0;
            if (start_wanted) {
                /* Rollback: the smallest window of every console's (a
                 * Switch's 2, a PC's 4), so the delay chosen from it covers
                 * the round trip on each. */
                int w = rollback_want;
                for (int k = 1; k < PORTS; k++)
                    if (peers[k].used && peers[k].rollback && peers[k].rollback_window < w)
                        w = peers[k].rollback_window;
                gdl_net_rollback_window = host_rollback_state(NULL) == 1 ? w : 0;
                if (rollback_want)
                    say(gdl_net_rollback_window ? "rollback in this session, a %d-frame window (every console's smallest)"
                                                : "this session runs in lockstep: a console has rollback off",
                        w);
                choose_delay();
                lobby.stage = GDL_NET_STARTING;
                if (make_blob() != 0)
                    return -1;
                say_characters();
                sending = 1;
                sess_difficulty = room_set.difficulty;
                sess_mp = room_set.mp_mode;
                room_in_game = 1;
                room_resend();
                room_tick();
                started_at = t;
                memset(resume_until, 0, sizeof resume_until);
                start_mask = 1;
                for (int i = 1; i < PORTS; i++)
                    if (peers[i].used)
                        start_mask |= (uint8_t)(1u << i);
                say("starting with %d players", players_now());
                /* The roster once more at once, so a joiner that came in
                 * just now has the others' addresses (the mesh) before
                 * the start; and on while the saves go. */
                roster_last_us = 0;
                host_roster();
            }
            continue;
        }
        /* Saves to everyone, then the start. */
        host_roster();
        if (t - last_send_us >= 10000u) {
            int all = 1;
            for (int i = 1; i < PORTS; i++) {
                Peer *p = &peers[i];
                if (!p->used)
                    continue;
                if (p->blob_next < blob_chunks) {
                    all = 0;
                    for (uint32_t c = p->blob_next; c < blob_chunks && c < p->blob_next + 8; c++) {
                        uint32_t off = c * CHUNK, len = blob_len - off < CHUNK ? blob_len - off : CHUNK;
                        if (off > blob_len)
                            len = 0;
                        header(&o, T_BLOB);
                        p32(&o, blob_len);
                        p16(&o, c);
                        p16(&o, blob_chunks);
                        p16(&o, len);
                        if (len)
                            pbytes(&o, blob + off, len);
                        send_to(&p->addr, &o);
                    }
                }
            }
            last_send_us = t;
            if (all) {
                for (int i = 1; i < PORTS; i++)
                    if (peers[i].used)
                        host_send_start(&peers[i]);
                say("saves sent; the game starts");
                begin_session();
                return 0;
            }
        }
        lobby_hook();
        if (t - started_at > 30000000u) {
            say("a player didn't take the saves in 30 s; playing alone");
            header(&o, T_BYE);
            p8(&o, NETW_BYE_HOST_ENDED);
            for (int i = 1; i < PORTS; i++)
                if (peers[i].used)
                    send_to(&peers[i].addr, &o);
            return -1;
        }
    }
}

/* A hello, or what goes with it, to the host. Joining again on a LAN: any of
 * them may be the host now, and only the host answers. */
static void hello_to_all(const Buf *o)
{
    send_to(&host_addr, o);
    for (int k = 0; k < again.at_n && !online && again.n; k++)
        if (!same_addr(&again.at[k], &host_addr))
            send_to(&again.at[k], o);
}

static int join_lobby(const char *address)
{
    struct sockaddr_in bcast[10];
    int nb = 0, found = 0, welcomed = 0;
    uint64_t last_find = 0, last_hello = 0, last_note = 0, began = now_us(), heard = 0;
    unsigned char *got = NULL;
    uint32_t got_next = 0, chunks = 0;

    key = 0;
    my_peer = NETW_NO_PEER;
    host_port = 0;
    lobby.mode = 2;
    lobby.again = again.n > 0;
    again.going = 0;
    memset(lobby.mesh_ping, 0xFF, sizeof(lobby.mesh_ping));
    for (int k = 0; k < PORTS; k++) {
        mates[k].rtt_ms = -1;
        mates[k].known = 0;
    }
    sim_start();
    say("sim settings here: %s", sim_here);
    if (online) {
        int r;
        lobby.online = 1;
        lobby.stage = GDL_NET_LOOKING;
        snprintf(lobby.code, sizeof(lobby.code), "%s", room_code);
        if (again.member) {
            /* Its place in the room comes along to this process's socket;
             * asking for the room then gives it again, and where the host
             * is now. */
            again.member = 0;
            room_handle = again.handle;
            room_key = again.room_key;
            room_peer = again.place;
            if (!room_here(3000000u))
                say("this console's place in room %s is gone; asking for another", room_code);
        }
        r = online_room_get();
        if (r)
            return r < 0 && again_room_error() ? JOIN_AGAIN : r;
        began = now_us();
        /* In the room: the host is port 0 behind the server. The
         * protocol 2 hello and welcome follow as on a LAN. */
        key = 0;
        stand_in(&host_addr, 0);
        found = 1;
        say("in room %s as player %u; saying hello to the host", room_code, swap_place(room_peer) + 1);
        lobby.stage = GDL_NET_JOINING;
    } else if (again.n) {
        host_addr = again.at[0];
        found = 1;
        say("asking %d players where the game's host is now", again.at_n);
        lobby.stage = GDL_NET_JOINING;
    } else if (SDL_strcasecmp(address, "auto") != 0) {
        if (parse_ip(address, &host_addr, udp_port) != 0) {
            say("address %s is not an IPv4 address (a.b.c.d or a.b.c.d:port); netplay off", address);
            return -1;
        }
        found = 1;
        say("joining %s", addr_str(&host_addr));
        lobby.stage = GDL_NET_JOINING;
    } else {
        uint32_t ip = local_ip();
        memset(bcast, 0, sizeof(bcast));
        bcast[0].sin_family = AF_INET;
        bcast[0].sin_addr.s_addr = htonl(INADDR_BROADCAST);
        bcast[0].sin_port = htons(udp_port);
        nb = 1;
        /* 255.255.255.255 never leaves a Switch, and a home network isn't
         * always a /24 (mesh routers hand out /22s), so the subnet's own
         * broadcast address is tried for every prefix from /24 to /16. In a
         * smaller subnet the extra ones reach at most one other machine on
         * a port nothing listens on. */
        if (ip) {
            for (int bits = 8; bits <= 16; bits++) {
                bcast[nb] = bcast[0];
                bcast[nb].sin_addr.s_addr = htonl(ip | ((1u << bits) - 1u));
                nb++;
            }
        }
        say("looking for a host on the LAN (port %u)", (unsigned)udp_port);
        lobby.stage = GDL_NET_LOOKING;
    }
    lobby.mode = 2;
    lobby.you = 0;
    for (;;) {
        Buf in, o;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t = now_us();
        int r;

        read_events();
        online_keepalive(0);
        punch_tick();
        if (found)
            snprintf(lobby.where, sizeof(lobby.where), "%s", online ? room_code : addr_str(&host_addr));
        if (lobby_hook() == GDL_NET_CANCEL) {
            if (found) {
                header(&o, T_BYE);
                p8(&o, NETW_BYE_CANCEL);
                send_to(&host_addr, &o);
            }
            free(got);
            return 1;
        }
        if (online && room_state != 1) {
            say("the room is gone from the server; netplay off");
            refuse(REFUSED_GONE);
            free(got);
            return -1;
        }
        if (!found && t - last_find > 500000u) {
            header(&o, T_FIND);
            for (int i = 0; i < nb; i++)
                send_to(&bcast[i], &o);
            last_find = t;
        }
        if (welcomed && !got) {
            join_ready_tick();
            join_chars_tick();
            mesh_lobby_tick();
        }
        if (found && !welcomed && t - last_hello > 250000u) {
            header(&o, T_KNOWS);
            p8(&o, NETW_KNOWS_FIRST_SEAT);
            hello_to_all(&o);
            header(&o, T_HELLO);
            p8(&o, (unsigned)strlen(GDL_NET_BUILD));
            pbytes(&o, GDL_NET_BUILD, strlen(GDL_NET_BUILD));
            p8(&o, (unsigned)strlen(sim_here));
            pbytes(&o, sim_here, strlen(sim_here));
            if (online) {
                /* Each room has its own token: another room's never goes
                 * to this host. */
                if (gdl_resume_reload(resume_local_key, room_key, resume_local))
                    resume_load_local();
                if (gdl_resume_present(resume_local)) {
                    p8(&o, RESUME_HELLO_TAG);
                    pbytes(&o, resume_local, sizeof resume_local);
                }
            }
            hello_to_all(&o);
            last_hello = t;
        }
        if (t - last_note > 5000000u) {
            if (last_note)
                say(found ? "waiting for the host to start" : "still looking for a host");
            last_note = t;
        }
        r = recv_one(&in, &h, &from, 5000);
        if (r == 0 && again.n && !welcomed && now_us() - began > AGAIN_ANSWER_US)
            return JOIN_AGAIN; /* no host there yet (or it moved in the room) */
        if (r == 0 && welcomed && again.going && now_us() - heard > AGAIN_SILENT_US) {
            /* Nothing waiting here either: the host is gone. */
            int over = now_us() - heard > timeout_us;
            if (again_can(over ? 1 : 2)) {
                free(got);
                return again_lobby("is silent");
            }
            if (over) {
                say("nothing heard from the host for %u s; netplay off", (unsigned)(timeout_us / 1000000u));
                refuse(REFUSED_LOST);
                free(got);
                return -1;
            }
        }
        if (r == -1 && found && same_addr(&from, &host_addr)) {
            say("the host at %s has a build with network protocol %u, this console %u: both need the same "
                "build; netplay off",
                addr_str(&from), h.proto, (unsigned)NETW_PROTO);
            refuse(REFUSED_BUILD);
            free(got);
            return -1;
        }
        if (r != 1)
            continue;
        {
            int type = (int)h.type;
            if (type == T_HERE && !found) {
                host_addr = from;
                found = 1;
                lobby.stage = GDL_NET_JOINING;
                say("found a host at %s (%u players)", addr_str(&from), g8(&in));
                continue;
            }
            if (type == T_PEERPADS) {
                if (welcomed)
                    mesh_packet(&in, &h, &from);
                continue;
            }
            /* On a LAN too the game under way may have a host that took the
             * place over, which answers with its own port (online:
             * host_plays_as). */
            if (!found || (h.peer != host_port && (online || welcomed || type != T_WELCOME || h.peer >= PORTS)))
                continue;
            for (int k = 0; k < again.at_n && !online && !welcomed; k++)
                if (same_addr(&from, &again.at[k]))
                    host_addr = from; /* the one that answers is the host */
            /* Before the welcome the host is known by its address; after,
             * by the key (join_packet follows it if it moves). */
            if (!welcomed ? !same_addr(&from, &host_addr) : h.key != key)
                continue;
            heard = now_us();
            if (welcomed && !same_addr(&from, &host_addr)) {
                say("the host now sends from %s (was %s)", addr_str(&from), addr_str(&host_addr));
                host_addr = from;
            }
            if (type == T_BYE && !welcomed && again.n)
                continue; /* the old host's, said more than once */
            if (type == T_BYE && !welcomed && online && in.left && in.r[0] == NETW_BYE_DROPPED)
                continue; /* for the host that had this place before, still on its way */
            if (type == T_BYE && welcomed) {
                unsigned why = g8(&in);
                if (why == NETW_BYE_REMOVED) {
                    say("the host removed this console from its lobby");
                    refuse(REFUSED_REMOVED);
                    free(got);
                    return -1;
                }
                /* A game under way goes on without this host, or goes back
                 * to its lobby. */
                if (again.going && (again_bye(why) || why == NETW_BYE_REGROUP) && again_can(1)) {
                    free(got);
                    return again_lobby(bye_reason(why));
                }
            }
            if (type == T_BYE) {
                say("the host closed the game");
                refuse(REFUSED_HOST_LEFT);
                free(got);
                return -1;
            }
            if (type == T_REJECT && !welcomed) {
                unsigned why = g8(&in);
                if (why == NETW_REJECT_REMOVED) {
                    say("the host removed this console from this game before; netplay off");
                    refuse(REFUSED_REMOVED);
                    free(got);
                    return -1;
                }
                if (why == NETW_REJECT_SETTING) {
                    char what[120], env[40], mine[64];
                    unsigned wn = g8(&in);
                    const char *eq;
                    if (wn >= sizeof(what))
                        wn = sizeof(what) - 1;
                    for (unsigned k = 0; k < wn; k++)
                        what[k] = (char)g8(&in);
                    what[in.bad ? 0 : wn] = 0;
                    plain(what);
                    eq = strchr(what, '=');
                    snprintf(env, sizeof(env), "%.*s", eq ? (int)(eq - what) : 0, what);
                    netsim_value_of(sim_here, env, mine, sizeof(mine));
                    snprintf(refused_line, sizeof(refused_line),
                             "%s is %s on the host and %s here. Every console needs the same: change it on this one "
                             "or the host's.",
                             env[0] ? env : "A setting", eq ? eq + 1 : "different", mine[0] ? mine : "different");
                    say("the host has %s, this console %s=%s: the game would differ; netplay off", what, env, mine);
                    refuse(REFUSED_SETTING);
                    free(got);
                    return -1;
                }
                if (why == NETW_REJECT_LOCKED) {
                    say("the host closed its game to new players; netplay off");
                    refuse(REFUSED_LOCKED);
                    free(got);
                    return -1;
                }
                if (why == NETW_REJECT_KEPT) {
                    unsigned mins = g8(&in);
                    snprintf(refused_line, sizeof(refused_line),
                             "Someone in the game lost the connection and can still come back. Try again in %u minute%s.",
                             mins ? mins : 1, mins > 1 ? "s" : "");
                    say("the only place left in the game is kept for a player who lost the connection (%u min); "
                        "netplay off", mins);
                    refuse(REFUSED_KEPT);
                    free(got);
                    return -1;
                }
                if (why == NETW_REJECT_PLAYING && again.n) {
                    say("the game can't take this console yet");
                    refused_online = online;
                    refuse(REFUSED_PLAYING);
                    free(got);
                    return JOIN_AGAIN;
                }
                if (why == NETW_REJECT_PLAYING) {
                    say("the host is mid-game; join again once it is back in its lobby; netplay off");
                    refused_online = online;
                    refuse(REFUSED_PLAYING);
                    free(got);
                    return -1;
                }
                say(why == NETW_REJECT_BUILD ? "the host has another build (both need the same one); netplay off"
                    : why == NETW_REJECT_PROTO ? "the host has another network protocol (both need the same build); netplay off"
                                               : "the host is full; netplay off");
                refuse(why == NETW_REJECT_BUILD || why == NETW_REJECT_PROTO ? REFUSED_BUILD : REFUSED_FULL);
                free(got);
                return -1;
            }
            if (type == T_WELCOME && !welcomed) {
                local_port = (int)g8(&in);
                /* Player 1 only from a host that took the place over. */
                if (in.bad || local_port < 0 || local_port >= PORTS || local_port == (int)h.peer || !h.key)
                    continue;
                {
                    unsigned sn = in.left ? g8(&in) : 0;
                    if (sn >= sizeof(sim_session))
                        sn = sizeof(sim_session) - 1;
                    for (unsigned k = 0; k < sn; k++)
                        sim_session[k] = (char)g8(&in);
                    sim_session[in.bad ? 0 : sn] = 0;
                    plain(sim_session);
                    say("sim settings (the session's, from the host): %s", sim_session);
                    again.going = in.left && g8(&in) != 0;
                }
                key = h.key;
                my_peer = (unsigned)local_port;
                host_port = h.peer;
                welcomed = 1;
                welcomed_us = now_us();
                ready_sent = -1;
                lobby.stage = GDL_NET_WAITING;
                lobby.you = local_port + 1;
                say("in: this console is player %d; waiting for the host to start", local_port + 1);
                join_chars_begin();
                continue;
            }
            if (!welcomed)
                continue;
            if (type == T_ROSTER) {
                join_roster(&in);
                continue;
            }
            if (type == T_CHARSACK) {
                uint32_t next = g16(&in);
                if (!in.bad && next > up_acked && next <= up_chunks)
                    up_acked = next;
                continue;
            }
            if (type == T_PING) {
                /* Back at once, with the host's clock as it came; it
                 * also says what the host has measured so far. */
                uint32_t seq = g32(&in);
                uint64_t sent = g64(&in);
                unsigned ms = g16(&in), est = g8(&in);
                if (in.bad)
                    continue;
                header(&o, T_PONG);
                p32(&o, seq);
                p64(&o, sent);
                /* How long it may have waited here before it was read
                 * (the lobby screen being drawn): not the network's. */
                p32(&o, hold_us > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)hold_us);
                send_to(&host_addr, &o);
                lobby.ping[0] = lobby.ping[local_port] = ms == 0xFFFFu ? -1 : (int)ms;
                lobby.delay = (int)est;
                if (ms != 0xFFFFu)
                    ss.rtt_us = ms * 1000u;
                continue;
            }
            if (type == T_BLOB) {
                uint32_t total = g32(&in), c = g16(&in), cn = g16(&in), len = g16(&in);
                if (in.bad || total > LATE_MAX || len > CHUNK || len > in.left)
                    continue;
                lobby.stage = GDL_NET_STARTING;
                if (!got) {
                    got = (unsigned char *)calloc(1, total ? total : 1);
                    if (!got)
                        return -1;
                    blob_len = total;
                    chunks = cn;
                }
                if (c == got_next && c < chunks && (uint64_t)c * CHUNK + len <= blob_len) {
                    memcpy(got + (size_t)c * CHUNK, in.r, len);
                    got_next++;
                }
                header(&o, T_BLOBACK);
                p16(&o, got_next);
                send_to(&host_addr, &o);
                continue;
            }
            if (type == T_LATE && got && got_next == chunks) {
                /* The game is under way: this console joins it, from its
                 * start (above, "Joining mid-game"). */
                uint64_t hv;
                unsigned d = g8(&in), rb, rw, dv, mv, resuming, tt;
                uint32_t start_len;
                start_mask = (uint8_t)g8(&in);
                hv = g64(&in);
                rb = g8(&in);
                rw = g8(&in);
                dv = g8(&in);
                mv = g8(&in);
                start_len = g32(&in);
                resuming = in.left ? g8(&in) : 0;
                tt = in.left ? g8(&in) : 0;
                if (in.bad || resuming > 1 || (resuming && (!online || !gdl_resume_present(resume_local))) ||
                    d < 1 || d > 10 || start_len > blob_len || start_len > BLOB_MAX)
                    continue;
                sess_difficulty = dv <= 2 ? (int)dv : -1;
                sess_mp = mv <= 2 ? (int)mv : -1;
                if (rw < 1 || (int)rw > rollback_want)
                    rw = (unsigned)rollback_want;
                gdl_net_rollback_window = rb && rollback_want ? (int)rw : 0;
                lobby.rollback = gdl_net_rollback_window ? 1 : rollback_want ? 2 : 0;
                delay = d;
                lobby.delay = (int)d;
                free(blob);
                blob = got;
                if (fnv(0xCBF29CE484222325ull, blob, start_len) != hv || late_unpack(start_len, (int)resuming) != 0) {
                    say("the host's saves came through damaged; netplay off");
                    return -1;
                }
                blob_hash = hv;
                blob_len = start_len;
                blob_chunks = (blob_len + CHUNK - 1) / CHUNK;
                say("the game is under way: this console joins it as player %d, catching up from its start "
                    "(players %x then, delay %u)", local_port + 1, start_mask, delay);
                begin_session();
                term = tt; /* the takeovers before this console came */
                cu_live_begin();
                return 0;
            }
            if (type == T_START && got && got_next == chunks) {
                uint64_t hv;
                unsigned d = g8(&in);
                unsigned rb, rw;
                start_mask = (uint8_t)g8(&in);
                hv = g64(&in);
                rb = g8(&in);
                rw = g8(&in); /* the session's window: every console's smallest */
                if (in.bad || d < 1 || d > 10)
                    continue;
                if (in.left >= 2) {
                    unsigned dv = g8(&in), mv = g8(&in);
                    sess_difficulty = dv <= 2 ? (int)dv : -1;
                    sess_mp = mv <= 2 ? (int)mv : -1;
                }
                if (rw < 1 || (int)rw > rollback_want)
                    rw = (unsigned)rollback_want;
                gdl_net_rollback_window = rb && rollback_want ? (int)rw : 0;
                lobby.rollback = gdl_net_rollback_window ? 1 : rollback_want ? 2 : 0;
                if (rollback_want)
                    say(gdl_net_rollback_window ? "rollback in this session, a %d-frame window"
                                                : "this session runs in lockstep: a console has rollback off",
                        gdl_net_rollback_window);
                delay = d;
                lobby.delay = (int)d;
                free(blob);
                blob = got;
                blob_hash = hv;
                if (fnv(0xCBF29CE484222325ull, blob, blob_len) != hv || unpack_blob() != 0) {
                    say("the host's saves came through damaged; netplay off");
                    return -1;
                }
                say("the game starts: %u players, delay %u frames", bits4(start_mask), delay);
                begin_session();
                join_send();
                return 0;
            }
        }
    }
}

/* GDL_NET_ROOM=any (join-online): quick join, as Find a game's Y does,
 * headless: the first open public room within 10 s. */
static int quick_join_pick(char *out)
{
    static GdlNetBrowse b;
    uint64_t start = now_us();
    int saved = mode;

    mode = 0;
    out[0] = 0;
    memset(&b, 0, sizeof(b));
    while (now_us() - start < 10000000u) {
        gdl_net_browse(&b, 0);
        if (b.state == GDL_NET_BROWSE_FAILED)
            break;
        if (b.state == GDL_NET_BROWSE_LISTED) {
            int i = gdl_net_browse_open(&b);
            if (i >= 0) {
                memcpy(out, b.rooms[i].code, 7);
                if (b.rooms[i].ping_ms > 0)
                    say("quick join: the closest open room is about %d ms away", b.rooms[i].ping_ms);
                else
                    say("quick join: the server gives no estimate for the room");
                break;
            }
        }
        SDL_Delay(20);
    }
    gdl_net_browse_stop();
    mode = saved;
    return out[0] ? 0 : -1;
}

/* GDL_NET_CATCHUP=<file>: a session played from a log (above, "The
 * session's log"). The run needs the logging console's sim settings, as a
 * reference run does. */
static int catchup_start(const char *path)
{
    NetLogFrame fr;
    NetLogReader r;
    uint32_t first = 0;

    memset(&cu, 0, sizeof(cu));
    cu.b = netlog_read_file(path, &cu.n, &first);
    if (!cu.b || first != 0) {
        say("GDL_NET_CATCHUP: %s isn't a session's log from its first frame; playing alone", path);
        free(cu.b);
        cu.b = NULL;
        return 0;
    }
    netlog_reader(&r, cu.b, cu.n, first);
    if (!netlog_next(&r, &fr)) {
        say("GDL_NET_CATCHUP: %s has no frames; playing alone", path);
        return 0;
    }
    start_mask = fr.mask;
    if (fr.ev_type == NETLOG_EV_START && fr.ev_len >= 3 && fr.ev[0] < NETS_MAX && fr.ev_len == fr.ev[0] + 3u) {
        unsigned sl = fr.ev[0];
        memcpy(sim_session, fr.ev + 1, sl);
        sim_session[sl] = 0;
        sess_difficulty = fr.ev[1 + sl] <= 2 ? fr.ev[1 + sl] : -1;
        sess_mp = fr.ev[2 + sl] <= 2 ? fr.ev[2 + sl] : -1;
        say("sim settings (the session's, from the log): %s", sim_session);
    }
    cu.last = fr.frame;
    while (netlog_next(&r, &fr))
        cu.last = fr.frame;
    netlog_reader(&cu.r, cu.b, cu.n, first);
    mode = 2;
    local_port = PORTS - 1;
    delay = 1;
    gdl_net_rollback_window = 0;
    gdl_net_configure(2);
    begin_session();
    log_on = 0;
    cu.on = 1;
    gdl_net_catching_up = 1;
    pace = 0;
    active = 1;
    say("catching up from %s: frames 0-%u, players %x at the start", path, (unsigned)cu.last, start_mask);
    return 0;
}

int gdl_net_start(void)
{
    const char *m = setting("GDL_NET", "off");
    int r;

    refused = REFUSED_NONE;
    if (setting("GDL_NET_CATCHUP", "")[0])
        return catchup_start(setting("GDL_NET_CATCHUP", ""));
    mode = gdl_config.net;
    if (!mode)
        return 0;
    udp_port = (uint16_t)atoi(setting("GDL_NET_PORT", "47474"));
    if (!udp_port)
        udp_port = DEFAULT_PORT;
    {
        /* auto (the default): the host picks it from the pings; a number
         * is used as it is. A joiner takes the host's from T_START. */
        const char *ds = setting("GDL_NET_DELAY", "auto");
        delay_auto = SDL_strcasecmp(ds, "auto") == 0;
        delay = delay_auto ? DELAY_MIN : (unsigned)atoi(ds);
        if (delay < 1)
            delay = 1;
        if (delay > 10)
            delay = 10;
    }
    {
        char what[16] = "";
        cut_frame = 0;
        if (sscanf(setting("GDL_NET_CUT", ""), "%u:%u:%15s", &cut_frame, &cut_ms, what) < 2)
            cut_frame = 0;
        cut_direct = strcmp(what, "direct") == 0;
        rebind_frame = (uint32_t)atoi(setting("GDL_NET_REBIND", "0"));
        leave_at = (uint32_t)atoi(setting("GDL_NET_LEAVE_AT", "0"));
        snprintf(late_end_how, sizeof(late_end_how), "%s", setting("GDL_NET_LATE_END", ""));
        {
            const char *c = setting("GDL_NET_CHAT_AT", "");
            unsigned f;
            int ph, used;
            chat_at_n = 0;
            while (chat_at_n < CHAT_AT_MAX && sscanf(c, "%u:%d%n", &f, &ph, &used) == 2) {
                chat_at_frame[chat_at_n] = f;
                chat_at_phrase[chat_at_n++] = ph;
                c += used;
                if (*c != ',')
                    break;
                c++;
            }
        }
        {
            const char *k = setting("GDL_NET_KICK", "0"), *c = strchr(k, ':');
            kick_player = atoi(k);
            kick_after_us = (c && atol(c + 1) > 0 ? (uint64_t)atol(c + 1) : 2000u) * 1000u;
        }
        remove_req = 0;
        ready_here = 0;
        ready_sent = -1;
        {
            /* auto: ready at once without a screen (tests, hardware runs);
             * with one, when the player says so. A number: that many ms
             * after the welcome. 0: only when the player says so. */
            const char *rs = setting("GDL_NET_READY", "auto");
            ready_after_ms = SDL_strcasecmp(rs, "auto") == 0 ? (gdl_net_lobby_hook ? -1 : 0)
                             : atol(rs) > 0                  ? atol(rs)
                                                             : -1;
        }
        leave_held_us = 0;
        lobby_busy_ms = (unsigned)atoi(setting("GDL_NET_LOBBY_BUSY_MS", "0"));
        if (lobby_busy_ms > 200)
            lobby_busy_ms = 200;
        cut_until_us = 0;
        wake_pending = 0;
    }
    timeout_us = (uint64_t)atoi(setting("GDL_NET_TIMEOUT", "20")) * 1000000u;
    if (timeout_us < 2 * LOST_US)
        timeout_us = 2 * LOST_US;
    pace = atoi(setting("GDL_NET_PACE", "1")) != 0;
    sync_on = atoi(setting("GDL_NET_SYNC", "1")) != 0;
    mesh_on = atoi(setting("GDL_NET_MESH", "1")) != 0;
    {
        /* GDL_NET_BEST_TEST=port:ms[,port:ms...] (tests): the host counts its
         * links to those players (1-4) that much slower. */
        const char *v = setting("GDL_NET_BEST_TEST", "");
        unsigned pl, ms;
        int used;
        while (sscanf(v, "%u:%u%n", &pl, &ms, &used) == 2) {
            if (pl >= 1 && pl <= PORTS)
                hand.test_ms[pl - 1] = ms;
            v += used;
            v += *v == ',' || *v == '+';
        }
    }
    hand.hold_s = (unsigned)atoi(setting("GDL_NET_BEST_HOLD", "30"));
    relay_only = atoi(setting("GDL_NET_RELAY_ONLY", "0")) != 0;
    drop_punch = atoi(setting("GDL_NET_DROP_PUNCH", "0")) != 0;
    fake_addrs = atoi(setting("GDL_NET_FAKE_ADDRS", "0")) != 0;
    skew_us = atoi(setting("GDL_NET_SKEW_US", "0"));
    if (skew_us < -5000 || skew_us > 5000)
        skew_us = 0;
    beat_every = 2;
    if (sscanf(setting("GDL_NET_BEAT_US", "0"), "%u:%u", &beat_us, &beat_every) < 1 || beat_us > 30000u)
        beat_us = 0;
    if (beat_every < 1)
        beat_every = 2;
    memset(&ss, 0, sizeof(ss));
    raise_frame = 0;
    raise_to = 0;
    rw_start = rw_waits = 0;
    rw_wait_us = 0;
    {
        const char *rs = setting("GDL_NET_RAISE", "auto");
        raise_setting = SDL_strcasecmp(rs, "auto") == 0 ? -1 : atoi(rs);
        raise_max = 0; /* the host sets it with the delay (choose_delay) */
    }
    {
        int c = atoi(setting("GDL_NET_ROLLBACK_COVER", "2"));
        rollback_cover = c < 0 ? 0u : c > DELAY_MAX ? (unsigned)DELAY_MAX : (unsigned)c;
    }
    memset(&repick, 0, sizeof(repick));
    {
        /* Rollback (src/game/rollback.c, which reads the same settings):
         * its window, 4 frames on the PC and 2 on the Switch. */
        /* Always on; GDL_ROLLBACK=0 is a test setting (every console, a
         * lockstep comparison), never the player's. */
        const char *rb = setting("GDL_ROLLBACK", "1"), *w = setting("GDL_ROLLBACK_WINDOW", "");
#ifdef __SWITCH__
        int def = 2;
#else
        int def = 4;
#endif
        rollback_want = atoi(rb) > 0 ? (atoi(w) > 0 ? atoi(w) : def) : 0;
        gdl_net_rollback_window = 0; /* the session's, from its start */
#ifdef __SWITCH__
        /* With the page-protection write tracker (src/game/netstate_wp.c,
         * on unless GDL_WT_PROTECT=0, a test setting): without it a
         * go-back's checked save is a full compare here (about 13 ms), so
         * this console reports rollback=0 (net_sim.c) and other consoles
         * refuse it. */
        if (rollback_want) {
            const char *wp = getenv("GDL_WT_PROTECT");
            if (wp && *wp && atoi(wp) <= 0) {
                say("GDL_WT_PROTECT=0: no rollback on this console, so only consoles with GDL_ROLLBACK=0 take it");
                rollback_want = 0;
            }
        }
#endif
    }
    {
        const char *wl = setting("GDL_NET_WAITLOG", "");
        if (wait_log)
            fclose(wait_log);
        wait_log = wl[0] ? fopen(wl, "w") : NULL;
    }
    desync_stop = SDL_strcasecmp(setting("GDL_NET_DESYNC", "stop"), "log") != 0;
    resync_on = atoi(setting("GDL_NET_RESYNC", "1")) != 0;
    copy_on = atoi(setting("GDL_NET_COPY", "1")) != 0;
    copy_fail_test = atoi(setting("GDL_NET_COPY_FAIL", "0")) != 0;
    late_allowed = atoi(setting("GDL_NET_LATE", "1")) != 0;
    snprintf(report_dir, sizeof(report_dir), "%s", gdl_xapi_user_dir());
    {
        char ds[48];
        snprintf(ds, sizeof(ds), delay_auto ? "delay from the pings" : "delay %u frames", delay);
        say("%s, build %s, protocol %u, %s, timeout %u s", m, GDL_NET_BUILD, (unsigned)NETW_PROTO, ds,
            (unsigned)(timeout_us / 1000000u));
    }
    memset(&lobby, 0, sizeof(lobby));
    room_serial = 0;
    room_serial_known = 0;
    sess_difficulty = sess_mp = -1;
    for (int i = 0; i < PORTS; i++)
        lobby.ping[i] = -1;
    lobby.delay_auto = delay_auto;
    lobby.delay = delay_auto ? 0 : (int)delay;
    lobby.rollback = rollback_want ? 1 : 0;
    gdl_net_configure(mode);
    /* Online: GDL_NET=host-online or join-online (the room's code in
     * GDL_NET_ROOM), or the start screen's gdl_net_set_online. */
    if (!online_room && strstr(m, "online"))
        /* A copy: net_title.c's settings for one session (_putenv_s) may
         * replace the variable, and its old string with it. */
        gdl_net_set_online(mode == 1 ? "" : setting("GDL_NET_ROOM", ""));
    online = online_room != NULL;
    if (online && mode == 2 && SDL_strcasecmp(online_room, "any") == 0) {
        char pick[8];
        if (quick_join_pick(pick) == 0) {
            say("quick join: the open public room %s", pick);
            gdl_net_set_online(pick);
        } else {
            say("quick join: no open public game");
        }
    }
    if (sock_up() != 0 || open_socket(mode == 1 && !online ? udp_port : 0) != 0) {
        say("can't open a UDP socket%s; playing alone", mode == 1 ? " on the port (in use?)" : "");
        mode = 0;
        online = 0;
        online_room = NULL;
        gdl_net_configure(0);
        return 0;
    }
    r = 0;
    if (online) {
        static int left_at_exit;
        const char *srv = gdl_net_server() ? gdl_net_server() : "";
        size_t k;
        servers_build(srv);
        if (srv_n == 0 || servers_next(0, 1) < 0) {
            say(srv_n ? "the server %s can't be found; online play off" :
                        "online play needs the server's address ([net] server = host:port in gdl.ini)", srv);
            if (srv_n)
                refuse(REFUSED_NO_ANSWER);
            r = -1;
        }
        memset(room_code, 0, sizeof(room_code));
        for (k = 0; mode == 2 && online_room[k] && k < 6; k++)
            room_code[k] = (char)SDL_toupper((unsigned char)online_room[k]);
        if (r == 0 && mode == 2 && (strlen(online_room) != 6 || strspn(room_code, ROOM_LETTERS) != 6)) {
            say("a room code is six letters and numbers from the host's screen; online play off");
            r = -1;
        }
        if (!left_at_exit) {
            /* After bye (atexit runs the other way round), so the others
             * hear the bye through the room before it closes. */
            atexit(online_leave);
            left_at_exit = 1;
        }
    }
    if (r == 0) {
        again_read();
        if (mode == 1)
            r = host_lobby(atoi(setting("GDL_NET_PLAYERS", "0")));
        else
            while ((r = join_lobby(setting("GDL_NET_ADDRESS", "auto"))) == JOIN_AGAIN && (r = again_wait()) == 0)
                ;
    }
    online_room = NULL;
    if (r == 0 && active)
        return 0;
    gdl_store_end(); /* the saves may be loaded already: a normal game next uses the disk's */
    free(blob);      /* a join's is only as big as its host's set; make_blob needs GDL_STORE_MAX */
    blob = NULL;
    online_leave();
    online = 0;
    close_sock(sock);
    sock = BAD_SOCK;
    memset(peers, 0, sizeof(peers));
    mode = 0;
    active = 0;
    gdl_net_configure(0);
    /* The rest of a start that came to nothing, the port the host gave too. */
    blob_len = blob_chunks = 0;
    late_forget();
    local_port = 0;
    if (r == 1) {
        say("left the lobby");
        return 1;
    }
    /* Only logged: the lobby's note stays why (no room has that code, the
     * server doesn't answer), which Join online shows (net_screen.c). */
    printf("gdl: net: playing alone\n");
    fflush(stdout);
    return 0;
}

/* Finding a game ------------------------------------------------------------
 *
 * docs/online.md, "Finding a game". Outside a session: a socket of its own
 * (the one gdl_net_start opens later is another), the servers as for a
 * room, a LIST every BROWSE_EVERY_US (or on refresh), padded to the size of
 * the answer wanted (the server never answers with more than it got). A
 * server silent for SERVER_TRY_US gives way to the next. */
#define BROWSE_EVERY_US 5000000u
static struct {
    int on;
    uint64_t sent_us, heard_us;
    int asked;       /* a LIST is out, not answered yet */
    uint32_t rtt_us; /* the least LIST-to-answer time this browse (0 none yet) */
} br;

void gdl_net_browse_stop(void)
{
    if (!br.on)
        return;
    br.on = 0;
    if (!mode && sock != BAD_SOCK) {
        close_sock(sock);
        sock = BAD_SOCK;
    }
}

static void browse_fail(GdlNetBrowse *b, const char *why)
{
    b->state = GDL_NET_BROWSE_FAILED;
    snprintf(b->note, sizeof(b->note), "%s", why);
    say("finding a game: %s", why);
    gdl_net_browse_stop();
}

static void browse_ask(void)
{
    unsigned char p[1 + 127 + 2];
    size_t bl = strlen(GDL_NET_BUILD), n = 0;
    if (bl > 127)
        bl = 127;
    p[n++] = (unsigned char)bl;
    memcpy(p + n, GDL_NET_BUILD, bl);
    n += bl;
    p[n++] = 0; /* from the first */
    p[n++] = 0;
    p[n++] = S_WANT_PING;
    server_send(S_LIST, p, n, 6 + 5 + GDL_NET_LIST_MAX * S_ENTRY_PING);
    br.sent_us = now_us();
    br.asked = 1;
}

/* Find a game's order: open rooms first, then the better estimate (in
 * signal bars, so a few ms don't move a room, and an unknown one last),
 * then the server's order (the fullest first). */
static int browse_rank(const GdlNetListed *l)
{
    int open = !l->in_game && !l->locked && l->players < l->max_players;
    return (open ? 0 : 8) + (4 - (l->ping_ms > 0 ? netw_bars(l->ping_ms, 0) : 0));
}

static void browse_got(GdlNetBrowse *b, const unsigned char *p, size_t n)
{
    unsigned total, count;
    size_t entry = p[5] == S_ROOMS_PING ? S_ENTRY_PING : S_ENTRY;
    uint64_t rtt = now_us() - br.sent_us;
    unsigned mine;

    if (n < 6 + 5)
        return;
    /* This console's round trip to the server, the least so far: the
     * other half of each estimate. */
    if (br.asked && rtt > 0 && rtt < 3000000u && (!br.rtt_us || rtt < br.rtt_us))
        br.rtt_us = (uint32_t)rtt;
    mine = (br.rtt_us + 500) / 1000;
    p += 6;
    n -= 6;
    total = p[0] | p[1] << 8;
    count = p[4];
    p += 5;
    n -= 5;
    b->n = 0;
    for (unsigned i = 0; i < count && (size_t)(i + 1) * entry <= n && b->n < GDL_NET_LIST_MAX; i++) {
        const unsigned char *e = p + (size_t)i * entry;
        GdlNetListed *l = &b->rooms[b->n];
        int ok = 1;
        for (int k = 0; k < 6; k++)
            ok &= e[k] && strchr(ROOM_LETTERS, e[k]) != NULL;
        if (!ok)
            continue;
        memcpy(l->code, e, 6);
        l->code[6] = 0;
        l->players = e[6] > PORTS ? PORTS : e[6];
        l->max_players = e[7] < 2 || e[7] > PORTS ? PORTS : e[7];
        l->in_game = (e[8] & S_FLAG_IN_GAME) != 0;
        l->locked = (e[8] & S_FLAG_LOCKED) != 0;
        l->difficulty = e[9] <= 2 ? e[9] : 1;
        l->mp_mode = e[10] <= 2 ? e[10] : 0;
        l->name[0] = (e[11] | e[12] << 8) % NETW_NAME_WORDS;
        l->name[1] = (e[13] | e[14] << 8) % NETW_NAME_WORDS;
        l->name[2] = e[15] % 99u;
        /* About the relayed round trip: the host's to the server and this
         * console's. A direct path is usually shorter. */
        l->ping_ms = 0;
        if (entry == S_ENTRY_PING && (e[16] | e[17] << 8) != 0 && br.rtt_us)
            l->ping_ms = (int)(e[16] | e[17] << 8) + (int)(mine ? mine : 1);
        b->n++;
    }
    for (int i = 1; i < b->n; i++) { /* stable: the server's order within a rank */
        GdlNetListed t = b->rooms[i];
        int j = i;
        while (j > 0 && browse_rank(&b->rooms[j - 1]) > browse_rank(&t)) {
            b->rooms[j] = b->rooms[j - 1];
            j--;
        }
        b->rooms[j] = t;
    }
    b->total = (int)total;
    b->state = GDL_NET_BROWSE_LISTED;
    b->note[0] = 0;
    br.asked = 0;
    br.heard_us = now_us();
}

void gdl_net_browse(GdlNetBrowse *b, int refresh)
{
    uint64_t t;

    if (mode)
        return; /* in a session: its socket is the session's */
    if (!br.on) {
        const char *srv = gdl_net_server() ? gdl_net_server() : "";
        memset(b, 0, sizeof(*b));
        b->state = GDL_NET_BROWSE_ASKING;
        if (!srv[0]) {
            browse_fail(b, "Online play is off: there is no server under [net] in gdl.ini.");
            return;
        }
        if (sock_up() != 0 || open_socket(0) != 0) {
            browse_fail(b, "This console has no network right now.");
            return;
        }
        br.on = 1;
        servers_build(srv);
        if (srv_n == 0 || servers_next(0, 1) < 0) {
            browse_fail(b, "The online server can't be found. Check the network and try again.");
            return;
        }
        br.asked = 0;
        br.sent_us = br.heard_us = 0;
        br.rtt_us = 0;
        browse_ask();
    }
    t = now_us();
    for (;;) {
        unsigned char raw[2048];
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = (int)recvfrom(sock, (char *)raw, sizeof(raw), 0, (struct sockaddr *)&from, &fl);
        if (n <= 0)
            break;
        if (from.sin_addr.s_addr != server_addr.sin_addr.s_addr || from.sin_port != server_addr.sin_port ||
            n < 7 || memcmp(raw, "GDLS", 4) != 0)
            continue;
        if ((raw[5] == S_ROOMS || raw[5] == S_ROOMS_PING) && raw[4] == S_VERSION) {
            browse_got(b, raw, (size_t)n);
        } else if (raw[5] == S_ERROR && raw[6] == S_ERR_VERSION) {
            room_error_min = n >= 8 ? raw[7] : S_VERSION + 1;
            browse_fail(b, server_error(S_ERR_VERSION));
            return;
        } else if (raw[5] == S_ERROR && raw[6] == 4) {
            br.asked = 0; /* slow down: the next ask is in BROWSE_EVERY_US */
            br.heard_us = t;
        }
    }
    if (br.asked && t - br.sent_us > SERVER_TRY_US) {
        if (servers_next(srv_at + 1, 1) >= 0) {
            say("finding a game: the server %s doesn't answer; trying the next", srv_list[srv_at]);
            br.rtt_us = 0;
            browse_ask();
        } else {
            browse_fail(b, "The online server doesn't answer, or is too old to list games. Try again later.");
        }
        return;
    }
    if (!br.asked && (refresh || t - br.heard_us >= BROWSE_EVERY_US))
        browse_ask();
}

int gdl_net_browse_open(const GdlNetBrowse *b)
{
    for (int i = 0; b && i < b->n; i++) {
        const GdlNetListed *l = &b->rooms[i];
        if (!l->in_game && !l->locked && l->players < l->max_players)
            return i;
    }
    return -1;
}

int gdl_net_bars(int ping_ms, int loss_pct)
{
    return netw_bars(ping_ms, loss_pct);
}
