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
 * gives it a port and the session key. At the start the host sends its
 * saves (the user folder's drive folders), which every joiner plays from
 * in a session folder of its own, so all consoles read the same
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
#include "gdl_platform.h"
#include "net_wire.h"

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
#define BLOB_MAX (8u << 20)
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
void (*gdl_net_dump)(const char *path, uint64_t frame);
void (*gdl_net_desync_hook)(unsigned frame, const char *report);
void (*gdl_net_notice_hook)(const char *text, const char *line);
void (*gdl_net_end_hook)(const char *title, const char *line);
static char report_dir[1024];
int (*gdl_net_lobby_hook)(const GdlNetLobby *lobby);
static GdlNetLobby lobby;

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
    uint32_t rtt[PINGS];   /* the last round trips, us */
    uint8_t rtt_clean[PINGS]; /* that one waited in neither console's socket */
    unsigned rtt_n, rtt_at;
    int rtt_path;          /* online: the link's path they were measured on */
    uint32_t ping_seq;
    uint64_t last_ping, in_us; /* the last ping; when it came in */
} Peer;

static int mode; /* 0 off, 1 host, 2 join */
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
static size_t biggest[16]; /* the largest datagram sent, by type */

static Merged merged[RING];
static uint32_t final_through; /* every merged frame up to here is known */
static uint8_t start_mask;
static int local_port;
static uint64_t deadline_us;
static uint64_t last_send_us;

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

/* Joiner. */
static struct sockaddr_in host_addr;
static uint64_t host_heard_us;
static int host_lost;
static unsigned host_bye; /* the host's T_BYE reason, 0 while it plays */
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
static int raise_setting;      /* GDL_NET_RAISE: -1 auto, 0 never, else the most */

/* Time and logs ------------------------------------------------------------ */

static uint64_t now_us(void)
{
    static uint64_t freq;
    if (!freq)
        freq = SDL_GetPerformanceFrequency();
    return SDL_GetPerformanceCounter() * 1000000u / freq;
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

/* Why the last gdl_net_start couldn't join, for the start screen to say
 * (gdl_net_refused): the host has another build, or no room for this
 * console. 0 when it joined, or failed for another reason. */
enum { REFUSED_NONE, REFUSED_BUILD, REFUSED_FULL };
static int refused;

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
        l = "The host already has four players.";
    }
    if (line)
        *line = l;
    return title;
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
static uint64_t room_key;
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

#define S_VERSION 1
enum { S_CREATE = 1, S_ROOM, S_JOIN, S_PEER, S_ERROR, S_KEEPALIVE, S_LEAVE, S_STATUS, S_JOINED, S_ADDRS,
       S_PUNCH_FAILED, S_REINTRO, S_INTRO, S_COOKIE };
/* The server's cookie for this console's address: a CREATE or JOIN without
 * it is answered with S_COOKIE only; asked again with it, the server knows
 * the request really came from here (docs/online.md). */
static uint64_t server_cookie;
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
} Link;
static Link links[PORTS];  /* by the other side's port: the host's 1-3, a joiner's 0 */
static int relay_only;     /* GDL_NET_RELAY_ONLY=1: never try a direct path (tests) */
static int drop_punch;     /* GDL_NET_DROP_PUNCH=1: ignore every punch (tests: the fallback) */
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
        ioctlsocket(sock, FIONBIO, &nb);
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
        b[3] = (unsigned char)(ntohl(to->sin_addr.s_addr) - 1);
        memcpy(b + NETW_RELAY_PREFIX, data, n);
        net_send(&server_addr, b, n + NETW_RELAY_PREFIX);
        return;
    }
    net_send(to, data, n);
}

static void online_control(const unsigned char *p, size_t n);
static int punch_from_peer(const struct sockaddr_in *from);
static void punch_got(int k, const NetHeader *h, const struct sockaddr_in *from);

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
    if (type < 16 && o->n > biggest[type])
        biggest[type] = o->n;
    send_raw(to, o->b, o->n);
}

/* Waits up to `us` for a datagram. 1: one of this protocol's, its header
 * in *h, *in at what follows; -1: another protocol's (h->proto, h->type);
 * -2: not ours; 0: nothing came. */
/* The last time the socket was seen empty, and how long the last datagram
 * read may have waited in it (for the lobby's round trips). */
static uint64_t empty_us, hold_us;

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
            if (k < 0 || netw_parse(in, raw, (size_t)n, h) != 1)
                return -2;
            /* A joiner's hello (before the welcome) has no key or port
             * yet; the session code checks them from there on. */
            if ((h->key != room_key && h->key != 0) || (h->peer != (unsigned)k && h->peer != NETW_NO_PEER))
                return -2;
            if ((h->type == T_PUNCH || h->type == T_PUNCH_ACK) && h->key == room_key && h->peer == (unsigned)k) {
                punch_got(k, h, from);
                return -2;
            }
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
        stand_in(from, raw[3]);
        r = netw_parse(in, raw + NETW_RELAY_PREFIX, (size_t)n - NETW_RELAY_PREFIX, h);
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

static void server_send(unsigned type, const unsigned char *payload, size_t n, size_t pad_to)
{
    unsigned char b[192]; /* a JOIN with a 127-byte build and the cookie is 155 */
    size_t len = 6 + n;
    if (len > sizeof(b))
        return;
    memcpy(b, "GDLS", 4);
    b[4] = S_VERSION;
    b[5] = (unsigned char)type;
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
    if (n < 6 || p[4] != S_VERSION)
        return;
    p += 6;
    n -= 6;
    switch (p[-1]) {
    case S_COOKIE: /* cookie, for the request again */
        if (n < 8 || room_state != 0)
            return;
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
        room_state = 1;
        return;
    case S_PEER: /* handle, peer, key, code */
        if (n < 11 || room_state == 1 || mode != 2)
            return;
        room_handle = (uint16_t)(p[0] | p[1] << 8);
        room_peer = p[2];
        room_key = 0;
        for (int i = 7; i >= 0; i--)
            room_key = room_key << 8 | p[3 + i];
        if (room_peer < 1 || room_peer >= PORTS)
            return;
        if (n >= 17 + 12)
            got_addrs(0, p + 17);
        room_state = 1;
        return;
    case S_JOINED: /* to the host: handle, peer, public, local */
        if (n < 15 || mode != 1 || room_state != 1 || (unsigned)(p[0] | p[1] << 8) != room_handle || p[2] < 1 ||
            p[2] >= PORTS)
            return;
        got_addrs(p[2], p + 3);
        return;
    case S_INTRO: /* handle, the other side's place, public, local */
        if (n < 15 || room_state != 1 || (unsigned)(p[0] | p[1] << 8) != room_handle || p[2] >= PORTS)
            return;
        if (mode == 1 ? p[2] >= 1 && peers[p[2]].used && !peers[p[2]].dropped : p[2] == 0)
            got_intro(p[2], p + 3);
        return;
    case S_ERROR:
        if (n < 1)
            return;
        room_error = p[0];
        if (room_state != 1) {
            room_state = -1;
        } else if (p[0] == 7) {
            /* The server forgot this console (it restarted, or the room
             * expired); nothing more will come through it. */
            say("the server: %s", server_error(p[0]));
            room_state = -1;
        }
        return;
    }
}

/* Every 15 s (every 3 s while a link is lost): the room stays open, the
 * router's NAT keeps the port, and a moved port reaches the server. */
static void online_keepalive(int lost)
{
    unsigned char b[11];
    uint64_t t = now_us();

    if (!online || room_state != 1 || t - last_keepalive_us < (lost ? 3000000u : 15000000u))
        return;
    last_keepalive_us = t;
    b[0] = (unsigned char)room_handle;
    b[1] = (unsigned char)(room_handle >> 8);
    b[2] = (unsigned char)room_peer;
    for (int i = 0; i < 8; i++)
        b[3 + i] = (unsigned char)(room_key >> (8 * i));
    server_send(S_KEEPALIVE, b, sizeof(b), 0);
}

static uint64_t last_bye_us; /* send_bye's last */

static void online_leave(void)
{
    unsigned char b[2];
    if (!online || room_state != 1 || sock == BAD_SOCK)
        return;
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
    netw_header(&o, (unsigned)type, room_peer, room_key);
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
    if (drop_punch || relay_only)
        return;
    if (h->type == T_PUNCH) {
        punch_send(T_PUNCH_ACK, from);
        if (l->path != GDL_NET_PATH_DIRECT)
            punch_send(T_PUNCH, from);
        return;
    }
    if (l->path == GDL_NET_PATH_DIRECT)
        return;
    l->direct = *from;
    l->path = GDL_NET_PATH_DIRECT;
    say("%s: a direct path (to its %s address)", link_name(k),
        addr_ok(&l->loc) && same_addr(from, &l->loc) ? "local" : "public");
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
    b[3] = (unsigned char)k;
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
        int in = mode == 1 ? (k > 0 && peers[k].used && !peers[k].dropped) : k == 0;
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
        int in = mode == 1 ? (k > 0 && peers[k].used && !peers[k].dropped) : k == 0;
        if (!in)
            continue;
        if (mode == 1)
            lobby.path[k] = l->path;
        else
            lobby.path[0] = lobby.path[room_peer] = l->path;
        if (!l->known) {
            if (mode == 1 && t - l->last_ask > 500000u) {
                unsigned char b[3] = {(unsigned char)room_handle, (unsigned char)(room_handle >> 8),
                                      (unsigned char)k};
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
        if (t - l->punch_from > PUNCH_FOR_US) {
            unsigned char b[3] = {(unsigned char)room_handle, (unsigned char)(room_handle >> 8), (unsigned char)k};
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

/* The room: the host makes one (CREATE), a joiner finds the host's by its
 * code (JOIN). Asked every half second until the server answers, for up to
 * 10 s. 0 when in, -1 when refused or no answer, 1 when the player backed
 * out. */
static int online_room_get(void)
{
    uint64_t start = now_us(), last = 0;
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
    }
    /* The cookie, none at first: the server answers with one. */
    cookie_at = n;
    memset(b + n, 0, 8);
    n += 8;
    server_cookie = 0;
    cookie_new = 0;
    say(mode == 1 ? "asking the server at %s for a room" : "asking the server at %s for room %s",
        addr_str(&server_addr), room_code);
    while (room_state == 0) {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t = now_us();
        if (t - start > 10000000u) {
            say("the server at %s doesn't answer", addr_str(&server_addr));
            return -1;
        }
        if (t - last > 500000u || cookie_new) {
            for (int i = 0; i < 8; i++)
                b[cookie_at + i] = (unsigned char)(server_cookie >> (8 * i));
            cookie_new = 0;
            server_send(mode == 1 ? S_CREATE : S_JOIN, b, n, S_MIN_ASK);
            last = t;
        }
        recv_one(&in, &h, &from, 20000);
        if (lobby_events() == GDL_NET_CANCEL) {
            room_state = -2;
            return 1;
        }
    }
    if (room_state < 0) {
        say("the server: %s", server_error(room_error));
        if (room_error == 3)
            refuse(REFUSED_BUILD);
        else if (room_error == 1)
            refuse(REFUSED_FULL);
        return -1;
    }
    last_keepalive_us = now_us();
    key = room_key;
    return 0;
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

/* The host's saves --------------------------------------------------------- */

/* The blob: for each file under the user folder's one-letter drive folders
 * (T, U, ...; not gdl.ini, logs or the texture pack), its path relative to
 * the user folder, its size and its bytes. */
static void blob_add(const void *p, size_t n)
{
    static uint32_t cap;
    if (blob_len + n > BLOB_MAX)
        return;
    if (blob_len + n > cap) {
        uint32_t c = cap ? cap : 65536;
        unsigned char *nb;
        while (c < blob_len + n)
            c *= 2;
        nb = (unsigned char *)realloc(blob, c);
        if (!nb)
            return;
        blob = nb;
        cap = c;
    }
    memcpy(blob + blob_len, p, n);
    blob_len += (uint32_t)n;
}

static void blob_u32(uint32_t v)
{
    unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16),
                          (unsigned char)(v >> 24)};
    blob_add(b, 4);
}

static unsigned blob_files;

static void blob_file(const char *full, const char *rel)
{
    FILE *f = fopen(full, "rb");
    long size;
    unsigned char *data;

    if (!f)
        return;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = size > 0 ? (unsigned char *)malloc((size_t)size) : NULL;
    if (size < 0 || (size > 0 && (!data || fread(data, 1, (size_t)size, f) != (size_t)size))) {
        free(data);
        fclose(f);
        return;
    }
    fclose(f);
    blob_u32((uint32_t)strlen(rel));
    blob_add(rel, strlen(rel));
    blob_u32((uint32_t)size);
    if (size)
        blob_add(data, (size_t)size);
    free(data);
    blob_files++;
}

static void blob_dir(const char *full, const char *rel, int depth)
{
    char f2[1024], r2[512];
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h;
    snprintf(f2, sizeof(f2), "%s/*", full);
    h = FindFirstFileA(f2, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        const char *name = fd.cFileName;
        int is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    DIR *d = opendir(full);
    struct dirent *e;
    if (!d)
        return;
    while ((e = readdir(d)) != NULL) {
        const char *name = e->d_name;
        struct stat st;
        int is_dir;
        snprintf(f2, sizeof(f2), "%s/%s", full, name);
        is_dir = stat(f2, &st) == 0 && S_ISDIR(st.st_mode);
#endif
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
            continue;
        /* At the top only the drive folders: one letter. */
        if (depth == 0 && (!is_dir || strlen(name) != 1))
            continue;
        snprintf(f2, sizeof(f2), "%s/%s", full, name);
        snprintf(r2, sizeof(r2), "%s%s%s", rel, *rel ? "/" : "", name);
        if (is_dir) {
            if (depth < 8)
                blob_dir(f2, r2, depth + 1);
        } else {
            blob_file(f2, r2);
        }
#ifdef _WIN32
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    }
    closedir(d);
#endif
}

const char *gdl_xapi_user_dir(void);  /* file.c */
void gdl_xapi_user_dir_reset(void);   /* file.c */
int gdl_host_mkdirs(const char *path); /* hostfs.c */

static void make_blob(void)
{
    blob_len = 0;
    blob_files = 0;
    blob_dir(gdl_xapi_user_dir(), "", 0);
    blob_chunks = (blob_len + CHUNK - 1) / CHUNK;
    if (!blob_chunks)
        blob_chunks = 1; /* one empty chunk, so the start always follows one */
    blob_hash = fnv(0xCBF29CE484222325ull, blob, blob_len);
    say("saves to send: %u files, %u bytes", blob_files, (unsigned)blob_len);
}

static void remove_tree(const char *path, int depth)
{
    char p2[1024];
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h;
    snprintf(p2, sizeof(p2), "%s/*", path);
    h = FindFirstFileA(p2, &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
            continue;
        snprintf(p2, sizeof(p2), "%s/%s", path, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < 8)
                remove_tree(p2, depth + 1);
            RemoveDirectoryA(p2);
        } else {
            DeleteFileA(p2);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(path);
    struct dirent *e;
    if (!d)
        return;
    while ((e = readdir(d)) != NULL) {
        struct stat st;
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
            continue;
        snprintf(p2, sizeof(p2), "%s/%s", path, e->d_name);
        if (stat(p2, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (depth < 8)
                remove_tree(p2, depth + 1);
            rmdir(p2);
        } else {
            remove(p2);
        }
    }
    closedir(d);
#endif
}

/* A joiner plays from <user folder>/netplay, emptied and filled with the
 * host's files. Its own saves are never read or written in a session. */
static int unpack_blob(void)
{
    char dir[1024], path[1200];
    uint32_t at = 0, files = 0;

    snprintf(dir, sizeof(dir), "%s/netplay", gdl_xapi_user_dir());
    gdl_host_mkdirs(dir);
    remove_tree(dir, 0);
    while (at + 4 <= blob_len) {
        uint32_t n = blob[at] | blob[at + 1] << 8 | blob[at + 2] << 16 | (uint32_t)blob[at + 3] << 24, size;
        char rel[512];
        char *slash;
        FILE *f;
        at += 4;
        if (n >= sizeof(rel) || at + n + 4 > blob_len)
            return -1;
        memcpy(rel, blob + at, n);
        rel[n] = 0;
        at += n;
        size = blob[at] | blob[at + 1] << 8 | blob[at + 2] << 16 | (uint32_t)blob[at + 3] << 24;
        at += 4;
        if (at + size > blob_len || strstr(rel, "..") || rel[0] == '/' || rel[0] == '\\')
            return -1;
        snprintf(path, sizeof(path), "%s/%s", dir, rel);
        slash = strrchr(path, '/');
        if (slash) {
            *slash = 0;
            gdl_host_mkdirs(path);
            *slash = '/';
        }
        f = fopen(path, "wb");
        if (!f || (size && fwrite(blob + at, 1, size, f) != size)) {
            if (f)
                fclose(f);
            return -1;
        }
        fclose(f);
        at += size;
        files++;
    }
#ifdef _WIN32
    _putenv_s("GDL_USER_DIR", dir);
#else
    setenv("GDL_USER_DIR", dir, 1);
#endif
    gdl_xapi_user_dir_reset();
    say("playing from the host's saves (%u files) in %s", files, dir);
    return 0;
}

/* The frame loop ------------------------------------------------------------ */

static void pump_events(void)
{
    static uint64_t last;
    uint64_t t = now_us();
    if (t - last < 50000u)
        return;
    last = t;
    if (!gdl_platform_poll()) {
        say("window closed");
        exit(0);
    }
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
    }
    return "no reason given";
}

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
            for (int i = 1; i < PORTS; i++)
                if (peers[i].used && !peers[i].dropped)
                    send_to(&peers[i].addr, &o);
        } else {
            send_to(&host_addr, &o);
        }
    }
}

static void say_sizes(void)
{
    say("largest packets sent: pads %u bytes, merged pads %u, saves %u (at most %u)",
        (unsigned)biggest[T_INPUT], (unsigned)biggest[T_MERGED], (unsigned)biggest[T_BLOB], (unsigned)NETW_MAX);
}

/* At exit: the others hear this console leave instead of waiting for the
 * timeout. */
static void bye(void)
{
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

static void tell_desync(uint32_t frame, int port, uint64_t mine_h, uint64_t theirs)
{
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
        p8(&o, close_by ? raise_to : 0);
        p16(&o, close_by ? (unsigned)(uint16_t)(int16_t)rel : 0);
    }
    p32(&o, first);
    at = o.n;
    p8(&o, 0);
    /* As many unacknowledged frames as WINDOW and the bytes allow. */
    for (uint32_t f = first; f <= final_through && count < WINDOW; f++) {
        Merged *m = slot(f);
        if (netw_room(&o) < NETW_MERGED_FRAME(bits4(m->mask)))
            break;
        p8(&o, m->mask);
        for (int i = 0; i < PORTS; i++)
            if (m->mask & (1u << i))
                ppad(&o, &m->pad[i]);
        count++;
    }
    o.b[at] = (unsigned char)count;
    send_to(&p->addr, &o);
}

static void host_send_start(Peer *p)
{
    Buf o;
    header(&o, T_START);
    p8(&o, delay);
    p8(&o, start_mask);
    p64(&o, blob_hash);
    send_to(&p->addr, &o);
}

static void host_check_hashes(void)
{
    for (int i = 1; i < PORTS; i++) {
        Peer *p = &peers[i];
        unsigned k;
        if (!p->used || p->dropped || p->hash_done || !p->hash_frame)
            continue;
        k = (p->hash_frame / HASH_EVERY) % HASHES;
        if (hashes[k].frame != p->hash_frame)
            continue;
        p->hash_done = 1;
        if (hashes[k].hash != p->hash)
            tell_desync(p->hash_frame, i, hashes[k].hash, p->hash);
        else
            checks_ok++;
    }
}

/* The joiner a packet is from: by the port in its header and the session
 * key, not by its address. When the address changed (a router's NAT gave
 * it a new port, or it came back on another), the host sends there from
 * now on. -1 for none of this session's. */
static int peer_of(const NetHeader *h, const struct sockaddr_in *from)
{
    Peer *p;

    if (h->key != key || h->peer < 1 || h->peer >= PORTS || !peers[h->peer].used)
        return -1;
    p = &peers[h->peer];
    if (!same_addr(&p->addr, from)) {
        say("player %u now sends from %s (was %s)", h->peer + 1, addr_str(from), addr_str(&p->addr));
        p->addr = *from;
    }
    return (int)h->peer;
}

/* A packet of another protocol, on the host: an older build gets an
 * answer it understands, saying why it can't join. */
static void host_other(const NetHeader *h, const struct sockaddr_in *from)
{
    static uint64_t last;
    unsigned char out[16];
    size_t n = h->proto == 1 ? netw_proto1_answer(out, sizeof(out), h->type) : 0;

    if (h->type != T_FIND && h->type != T_HELLO)
        return;
    if (n)
        send_raw(from, out, n);
    if (h->type == T_HELLO && now_us() - last > 2000000u) {
        last = now_us();
        say("%s has a build with network protocol %u, this console %u: not let in (both need the same build)",
            addr_str(from), h->proto, (unsigned)NETW_PROTO);
    }
}

static void host_drop(int i, const char *why)
{
    Peer *p = &peers[i];
    p->dropped = 1;
    p->drop_frame = final_through + 1;
    say("player %d %s (from frame %u on)", i + 1, why, (unsigned)p->drop_frame);
}

/* One packet on the host, in a session. */
static void host_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from)
{
    int i = peer_of(h, from);
    Peer *p;

    if (i < 0)
        return;
    p = &peers[i];
    if (p->dropped)
        return;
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
        host_drop(i, what);
        return;
    }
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
    }
}

/* Frames whose pads are all in are final; 1 if any became so. */
static int host_finalize(void)
{
    int any = 0;

    for (;;) {
        uint32_t f = final_through + 1;
        Merged *m = slot(f);
        if (f > own_through)
            break;
        for (int i = 1; i < PORTS; i++)
            if (peers[i].used && !peers[i].dropped && peers[i].have_through < f)
                return any;
        memset(m, 0, sizeof(*m));
        m->frame = f;
        m->final = 1;
        m->mask = 1;
        m->pad[0] = own[f & (RING - 1)];
        for (int i = 1; i < PORTS; i++)
            if (peers[i].used && !(peers[i].dropped && f >= peers[i].drop_frame)) {
                m->mask |= (uint8_t)(1u << i);
                m->pad[i] = peers[i].in[f & (RING - 1)];
            }
        final_through = f;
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
    say("frame %u: the delay is now %u frames (was %u): frames kept waiting for pads", (unsigned)n, raise_to, delay);
    delay = raise_to;
    ss.raises++;
}

/* On the host, after each frame: waits that add up in a window raise the
 * delay a frame, up to raise_max. */
static void raise_check(uint32_t n, uint64_t wait)
{
    if (!raise_max || n < RAISE_WINDOW || delay >= raise_max || raise_to > delay)
        return;
    /* After a raise, the waits that brought it (a stall goes on a while)
     * don't count again: the new delay gets RAISE_COOL frames first. */
    if (raise_frame && n < raise_frame + RAISE_COOL)
        return;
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
     * that carries it says so too. */
    raise_frame = final_through + 2;
    raise_to = delay + 1;
    say("frame %u: %u waits for pads, %u ms, in %u frames: the delay goes to %u frames at frame %u", (unsigned)n,
        rw_waits, (unsigned)(rw_wait_us / 1000), (unsigned)(n - rw_start + 1), raise_to, (unsigned)raise_frame);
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
    if (f && ftell(f) > 256 * 1024) { /* a line a session: keep it small */
        fclose(f);
        f = fopen(path, "w");
    }
    if (!f)
        return;
    fprintf(f, "%04d-%02d-%02d %02d:%02d %s %s: %s\n", tm ? tm->tm_year + 1900 : 0, tm ? tm->tm_mon + 1 : 0,
            tm ? tm->tm_mday : 0, tm ? tm->tm_hour : 0, tm ? tm->tm_min : 0, GDL_NET_BUILD,
            mode == 1 ? "host" : "joiner", line);
    fclose(f);
}

static void host_frame(uint32_t n)
{
    uint64_t waited_from = 0, told = 0, t_in = now_us(), have = 0, late = 0;

    raise_apply(n, own);
    local_pad(&own[(n + delay) & (RING - 1)]);
    own_through = n + delay;
    if (n % HASH_EVERY == 0 && gdl_net_hash) {
        unsigned k = (n / HASH_EVERY) % HASHES;
        hashes[k].frame = n;
        hashes[k].hash = gdl_net_hash();
    }
    {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        int r;
        while ((r = recv_one(&in, &h, &from, 0)) != 0)
            if (r == 1)
                host_packet(&in, &h, &from);
            else if (r == -1)
                host_other(&h, &from);
    }
    /* How far ahead of need each joiner's pads are (its time sync). */
    for (int i = 1; i < PORTS; i++)
        if (peers[i].used && !peers[i].dropped)
            peers[i].lead = (int)((int64_t)peers[i].have_through - (int64_t)n);
    for (;;) {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t = now_us();
        int progress, r;

        while ((r = recv_one(&in, &h, &from, 0)) != 0)
            if (r == 1)
                host_packet(&in, &h, &from);
            else if (r == -1)
                host_other(&h, &from);
        host_check_hashes();
        {
            int lost = 0;
            for (int i = 1; i < PORTS; i++)
                lost |= peers[i].used && !peers[i].dropped && peers[i].lost;
            online_keepalive(lost);
            punch_tick();
        }
        progress = host_finalize();
        t = now_us();
        if (progress || t - last_send_us >= 8000u) {
            for (int i = 1; i < PORTS; i++) {
                if (peers[i].used && !peers[i].dropped && !peers[i].playing)
                    host_send_start(&peers[i]);
                host_send(&peers[i], i);
            }
            last_send_us = t;
        }
        for (int i = 1; i < PORTS; i++) {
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
                host_drop(i, what);
            }
        }
        if (final_through >= n && !have)
            have = t;
        if (final_through >= n && t >= deadline_us) {
            int lead = 64;
            for (int i = 1; i < PORTS; i++)
                if (peers[i].used && !peers[i].dropped && peers[i].lead < lead)
                    lead = peers[i].lead;
            late = frame_stats(n, t_in, have, t, lead, 0);
            break;
        }
        if (final_through < n) {
            char text[64], line[96];
            int k = 0, lost = 0;
            if (!waited_from)
                waited_from = t;
            text[0] = 0;
            for (int i = 1; i < PORTS; i++)
                if (peers[i].used && !peers[i].dropped && peers[i].have_through < n) {
                    snprintf(text + strlen(text), sizeof(text) - strlen(text), "%s%d", k++ ? ", " : "", i + 1);
                    lost |= peers[i].lost;
                }
            if (t - waited_from > 1000000u && t - told > 2000000u) {
                say("frame %u: waiting for player %s", (unsigned)n, text);
                told = t;
            }
            {
                char shown[64];
                snprintf(shown, sizeof(shown), "Waiting for player%s %s", k > 1 ? "s" : "", text);
                line[0] = 0;
                if (lost)
                    snprintf(line, sizeof(line), "The connection was lost; it drops out after %u s.",
                             (unsigned)(timeout_us / 1000000u));
                notice(t - waited_from, shown, line);
            }
            if (t - waited_from > 100000u)
                pump_events();
        }
        {
            uint64_t wait = final_through >= n ? deadline_us - t : 2000u;
            if (wait > 2000u)
                wait = 2000u;
            if ((r = recv_one(&in, &h, &from, wait ? wait : 1)) == 1)
                host_packet(&in, &h, &from);
            else if (r == -1)
                host_other(&h, &from);
        }
    }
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
    send_to(&host_addr, &o);
}

/* The session is over on this joiner: say why, show it, and exit. */
static void join_end(int code, const char *title, const char *line)
{
    say("%s; the session is over", title);
    stats_end();
    say_sizes();
    active = 0;
    fflush(stdout);
    if (gdl_net_end_hook)
        gdl_net_end_hook(title, line);
    exit(code);
}

static void join_packet(Buf *in, const NetHeader *h, const struct sockaddr_in *from)
{
    /* The host is known by its port (0) and the key; it may move too. */
    if (h->key != key || h->peer != 0)
        return;
    if (!same_addr(from, &host_addr)) {
        say("the host now sends from %s (was %s)", addr_str(from), addr_str(&host_addr));
        host_addr = *from;
    }
    host_heard_us = now_us();
    if (host_lost) {
        host_lost = 0;
        link_back(0);
        say("the host is back%s",
            !online ? "" : links[0].path == GDL_NET_PATH_DIRECT ? " (direct)" : " (through the server)");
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
        if (why != NETW_BYE_DESYNC)
            join_end(0, why == NETW_BYE_DROPPED ? "The host dropped this console" : "The host ended the game",
                     "Start a new LAN game from the start screen to play again.");
        return;
    }
    if (h->type != T_MERGED)
        return;
    {
        uint32_t ack = g32(in), dsf = g32(in);
        int lead = (int)(signed char)(unsigned char)g8(in);
        unsigned rt = g8(in);
        int rel = (int16_t)(uint16_t)g16(in);
        uint32_t first = g32(in);
        unsigned count = g8(in);
        if (in->bad)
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
            if (f == final_through + 1) {
                uint8_t was = slot(final_through)->mask;
                m.frame = f;
                m.final = 1;
                *slot(f) = m;
                final_through = f;
                for (int i = 1; i < PORTS; i++)
                    if ((was & ~m.mask) & (1u << i))
                        say("player %d dropped out (from frame %u on)", i + 1, (unsigned)f);
            }
        }
    }
}

static void join_recv_all(void)
{
    Buf in;
    NetHeader h;
    struct sockaddr_in from;
    int r;
    while ((r = recv_one(&in, &h, &from, 0)) != 0)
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

static void join_frame(uint32_t n)
{
    uint64_t waited_from = 0, told = 0, t_in = now_us(), have = 0;

    raise_apply(n, mine);
    local_pad(&mine[(n + delay) & (RING - 1)]);
    input_through = n + delay;
    if (n % HASH_EVERY == 0 && gdl_net_hash) {
        pend_hash_frame = n;
        pend_hash = gdl_net_hash();
    }
    join_send();
    last_send_us = now_us();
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
        t = now_us();
        if (t - last_send_us >= 8000u) {
            join_send();
            last_send_us = t;
        }
        /* Until the host's first frame comes, it may still be loading:
         * not lost yet (the timeout still holds). */
        if (!host_lost && t - host_heard_us > (final_through > delay ? LOST_US : START_GRACE_US)) {
            host_lost = 1;
            say("nothing heard from the host for %u s at frame %u; the link is lost (the session ends after %u s)",
                (unsigned)(LOST_US / 1000000u), (unsigned)n, (unsigned)(timeout_us / 1000000u));
        }
        if (host_lost)
            online_reintro(0);
        if (t - host_heard_us > timeout_us) {
            char line[96];
            snprintf(line, sizeof(line), "Nothing came from the host for %u seconds.",
                     (unsigned)(timeout_us / 1000000u));
            join_end(3, "The host is gone", line);
        }
        if (final_through >= n && !have)
            have = t;
        if (final_through >= n && t >= deadline_us) {
            frame_stats(n, t_in, have, t, host_lead, (int)((int64_t)final_through - (int64_t)n));
            break;
        }
        if (final_through < n) {
            if (!waited_from)
                waited_from = t;
            else if (t - waited_from > 1000000u && t - told > 2000000u) {
                say("frame %u: waiting for the host", (unsigned)n);
                told = t;
            }
            if (host_bye == NETW_BYE_DESYNC && t - waited_from > 1000000u) {
                /* The host stopped on a desync and its last pads didn't
                 * come: stop here too. */
                desync_frame = desync_frame == UINT32_MAX ? n : desync_frame;
                host_gone_stop = 1;
                return;
            }
            {
                char line[96];
                line[0] = 0;
                if (host_lost)
                    snprintf(line, sizeof(line), "The connection was lost; the game ends after %u s.",
                             (unsigned)(timeout_us / 1000000u));
                notice(t - waited_from, "Waiting for the host", line);
            }
            if (t - waited_from > 100000u)
                pump_events();
        }
        {
            uint64_t wait = final_through >= n ? deadline_us - t : 2000u;
            if (wait > 2000u)
                wait = 2000u;
            if (recv_one(&in, &h, &from, wait ? wait : 1) == 1)
                join_packet(&in, &h, &from);
        }
    }
}

#define DESYNC_GRACE 90u

static void desync_stop_now(uint32_t n)
{
    char path[1200];

    path[0] = 0;
    if (gdl_net_dump) {
        snprintf(path, sizeof(path), "%s/desync-%u-%s.txt", report_dir[0] ? report_dir : ".", (unsigned)n,
                 mode == 1 ? "host" : "join");
        gdl_net_dump(path, n);
        say("the game state at frame %u is in %s; compare it with the other console's", (unsigned)n, path);
    }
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

void gdl_net_frame(void)
{
    uint32_t n = (uint32_t)gdl_clock_frame();
    uint64_t t;

    if (!active)
        return;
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
    if (mode == 1)
        host_frame(n);
    else
        join_frame(n);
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

/* This console's pad for a frame, with the movie tag while it's done. */
static void local_pad(GdlNetPad *p)
{
    gdl_pad_local_state(p);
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

static unsigned lobby_busy_ms; /* GDL_NET_LOBBY_BUSY_MS (tests): each lobby pass this long, as a drawn screen is */

static int lobby_hook(void)
{
    if (lobby_busy_ms)
        SDL_Delay(lobby_busy_ms);
    return gdl_net_lobby_hook ? gdl_net_lobby_hook(&lobby) : GDL_NET_KEEP;
}

static int lobby_events(void)
{
    pump_events();
    return lobby_hook();
}

static struct {
    int saved, fixed_clock, interpolate, vsync;
} before;

void gdl_net_configure(int m)
{
    if (!before.saved) {
        before.saved = 1;
        before.fixed_clock = gdl_config.fixed_clock;
        before.interpolate = gdl_config.interpolate;
        before.vsync = gdl_config.vsync;
    }
    gdl_config.net = m;
    if (!m) {
        gdl_config.fixed_clock = before.fixed_clock;
        gdl_config.interpolate = before.interpolate;
        if (before.vsync != gdl_config.vsync) {
            gdl_config.vsync = before.vsync;
            gdl_platform_set_vsync(gdl_config.vsync);
        }
        gdl_clock_init(gdl_config.fixed_clock);
        return;
    }
    gdl_config.fixed_clock = 1;
    gdl_config.interpolate = 0;
    if (gdl_config.vsync) {
        gdl_config.vsync = 0;
        gdl_platform_set_vsync(0);
    }
    gdl_clock_init(1);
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
    host_heard_us = now_us();
    deadline_us = now_us();
    gdl_clock_set_frame_us(FRAME_US);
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
    return any ? delay_for(worst) : 0;
}

/* In the lobby, every PING_EVERY_US: a ping to each joiner (it answers
 * T_PONG), carrying what the host has for it so far, so its own lobby
 * shows the same. Online, a link that changed its path starts its count
 * again: the delay is for the path the game will use. */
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
        if (t - p->last_ping < PING_EVERY_US)
            continue;
        p->last_ping = t;
        header(&o, T_PING);
        p32(&o, ++p->ping_seq);
        p64(&o, t);
        p16(&o, q == UINT32_MAX ? 0xFFFFu : q / 1000 > 0xFFFE ? 0xFFFEu : (unsigned)((q + 500) / 1000));
        p8(&o, delay_now());
        send_to(&p->addr, &o);
    }
    lobby.delay = (int)delay_now();
}

/* A pong: the round trip, less what is known of the time the ping waited
 * in the joiner's socket (it says, in the pong) and the pong in this one's,
 * while either console was busy drawing its lobby. A sample where both
 * waited under PING_CLEAN_US is exact; others count the network as half
 * of what they could have waited. */
#define PING_CLEAN_US 3000u
static void host_pong(Peer *p, Buf *in)
{
    uint64_t t = now_us(), sent, held, rtt;

    (void)g32(in);
    sent = g64(in);
    held = hold_us;
    if (in->left >= 4)
        held += g32(in); /* the joiner's */
    if (in->bad || sent > t || t - sent > 5000000u)
        return;
    rtt = t - sent;
    p->rtt_clean[p->rtt_at] = held < PING_CLEAN_US;
    if (held >= PING_CLEAN_US)
        rtt = held / 2 < rtt ? rtt - held / 2 : 0;
    p->rtt[p->rtt_at] = (uint32_t)rtt;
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
    if (delay_auto) {
        delay = delay_for(worst);
        say("delay %u frames, from the pings (the slowest round trip, player %d's, %u ms)", delay, who + 1,
            (unsigned)((worst + 500) / 1000));
    } else {
        say("delay %u frames, as [net] delay sets", delay);
    }
    /* auto: a delay from the pings may go up to two frames more (at least
     * to 4) if frames keep waiting; one that is set stays. */
    if (raise_setting < 0)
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
    int sending = 0, start_wanted = 0, ping_note = 0;

    my_peer = 0;
    if (online) {
        int r;
        lobby.mode = 1;
        lobby.stage = GDL_NET_LOOKING;
        lobby.you = 1;
        lobby.online = 1;
        r = online_room_get();
        if (r)
            return r;
        snprintf(lobby.code, sizeof(lobby.code), "%s", room_code);
        snprintf(lobby.where, sizeof(lobby.where), "%s", room_code);
        lobby.stage = GDL_NET_WAITING;
        say("hosting online: room code %s (protocol %u); %s", room_code, (unsigned)NETW_PROTO,
            want > 1 ? "starting when everyone is in" : "press START to begin once the others are in");
        if (want > 1)
            say("waiting for %d players in all", want);
    } else {
        uint32_t ip = local_ip();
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
    }
    for (;;) {
        Buf in, o;
        NetHeader h;
        struct sockaddr_in from;
        uint64_t t = now_us();
        int r = recv_one(&in, &h, &from, 5000);

        online_keepalive(0);
        punch_tick();
        if (r == -1)
            host_other(&h, &from);
        if (r == 1) {
            int type = (int)h.type, i = peer_of(&h, &from);
            if (i < 0 && h.key == 0)
                i = peer_at(&from);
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
                send_to(&from, &o);
            } else if (type == T_HELLO && !sending) {
                unsigned n = g8(&in);
                char build[NETW_HELLO_BUILD + 1];
                const char *any = setting("GDL_NET_ANY_BUILD", "0");
                if (n > NETW_HELLO_BUILD)
                    n = NETW_HELLO_BUILD;
                for (unsigned k = 0; k < n; k++)
                    build[k] = (char)g8(&in);
                build[n] = 0;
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
                if (i < 0 && online) {
                    /* The server's place for it is its port. */
                    i = (int)ntohl(from.sin_addr.s_addr) - 1;
                    if (i < 1 || i >= PORTS || peers[i].used)
                        continue;
                    memset(&peers[i], 0, sizeof(peers[i]));
                    peers[i].used = 1;
                    peers[i].addr = from;
                    peers[i].in_us = now_us();
                    say("player %d joined through the server (%d in all)", i + 1, players_now());
                }
                if (i < 0) {
                    for (i = 1; i < PORTS && peers[i].used; i++)
                        ;
                    if (i == PORTS) {
                        netw_header(&o, T_REJECT, 0, 0);
                        p8(&o, NETW_REJECT_FULL);
                        send_to(&from, &o);
                        continue;
                    }
                    memset(&peers[i], 0, sizeof(peers[i]));
                    peers[i].used = 1;
                    peers[i].addr = from;
                    peers[i].in_us = now_us();
                    say("player %d joined from %s (%d in all)", i + 1, addr_str(&from), players_now());
                }
                /* The welcome carries the session key in its header. */
                header(&o, T_WELCOME);
                p8(&o, (unsigned)i);
                send_to(&from, &o);
            } else if (type == T_BYE && i > 0 && !sending) {
                peers[i].used = 0;
                say("player %d left the lobby (%d in all)", i + 1, players_now());
            } else if (type == T_PONG && i > 0 && h.key == key) {
                host_pong(&peers[i], &in);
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
            return -1;
        }
        if (!sending) {
            int hk;
            host_ping();
            pump_events();
            hk = lobby_hook();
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
            /* The start waits for every joiner's pings (a few seconds at
             * most), for the delay. */
            if (start_wanted && !pings_ready()) {
                if (!ping_note) {
                    say("measuring each player's round trip for the delay");
                    ping_note = 1;
                }
                continue;
            }
            if (start_wanted) {
                choose_delay();
                lobby.stage = GDL_NET_STARTING;
                make_blob();
                sending = 1;
                started_at = t;
                start_mask = 1;
                for (int i = 1; i < PORTS; i++)
                    if (peers[i].used)
                        start_mask |= (uint8_t)(1u << i);
                say("starting with %d players", players_now());
            }
            continue;
        }
        /* Saves to everyone, then the start. */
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

static int join_lobby(const char *address)
{
    struct sockaddr_in bcast[10];
    int nb = 0, found = 0, welcomed = 0;
    uint64_t last_find = 0, last_hello = 0, last_note = 0;
    unsigned char *got = NULL;
    uint32_t got_next = 0, chunks = 0;

    key = 0;
    my_peer = NETW_NO_PEER;
    lobby.mode = 2;
    if (online) {
        int r;
        lobby.online = 1;
        lobby.stage = GDL_NET_LOOKING;
        snprintf(lobby.code, sizeof(lobby.code), "%s", room_code);
        r = online_room_get();
        if (r)
            return r;
        /* In the room: the host is port 0 behind the server. The
         * protocol 2 hello and welcome follow as on a LAN. */
        key = 0;
        stand_in(&host_addr, 0);
        found = 1;
        say("in room %s as player %u; saying hello to the host", room_code, room_peer + 1);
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

        pump_events();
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
            free(got);
            return -1;
        }
        if (!found && t - last_find > 500000u) {
            header(&o, T_FIND);
            for (int i = 0; i < nb; i++)
                send_to(&bcast[i], &o);
            last_find = t;
        }
        if (found && !welcomed && t - last_hello > 250000u) {
            header(&o, T_HELLO);
            p8(&o, (unsigned)strlen(GDL_NET_BUILD));
            pbytes(&o, GDL_NET_BUILD, strlen(GDL_NET_BUILD));
            send_to(&host_addr, &o);
            last_hello = t;
        }
        if (t - last_note > 5000000u) {
            if (last_note)
                say(found ? "waiting for the host to start" : "still looking for a host");
            last_note = t;
        }
        r = recv_one(&in, &h, &from, 5000);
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
            if (!found || h.peer != 0)
                continue;
            /* Before the welcome the host is known by its address; after,
             * by the key (join_packet follows it if it moves). */
            if (!welcomed ? !same_addr(&from, &host_addr) : h.key != key)
                continue;
            if (welcomed && !same_addr(&from, &host_addr)) {
                say("the host now sends from %s (was %s)", addr_str(&from), addr_str(&host_addr));
                host_addr = from;
            }
            if (type == T_BYE) {
                say("the host closed the game");
                free(got);
                return -1;
            }
            if (type == T_REJECT && !welcomed) {
                unsigned why = g8(&in);
                say(why == NETW_REJECT_BUILD ? "the host has another build (both need the same one); netplay off"
                    : why == NETW_REJECT_PROTO ? "the host has another network protocol (both need the same build); netplay off"
                                               : "the host is full; netplay off");
                refuse(why == NETW_REJECT_BUILD || why == NETW_REJECT_PROTO ? REFUSED_BUILD : REFUSED_FULL);
                free(got);
                return -1;
            }
            if (type == T_WELCOME && !welcomed) {
                local_port = (int)g8(&in);
                if (in.bad || local_port < 1 || local_port >= PORTS || !h.key)
                    continue;
                key = h.key;
                my_peer = (unsigned)local_port;
                welcomed = 1;
                lobby.stage = GDL_NET_WAITING;
                lobby.you = local_port + 1;
                say("in: this console is player %d; waiting for the host to start", local_port + 1);
                continue;
            }
            if (!welcomed)
                continue;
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
                if (in.bad || total > BLOB_MAX || len > CHUNK || len > in.left)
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
            if (type == T_START && got && got_next == chunks) {
                uint64_t hv;
                unsigned d = g8(&in);
                start_mask = (uint8_t)g8(&in);
                hv = g64(&in);
                if (in.bad || d < 1 || d > 10)
                    continue;
                delay = d;
                lobby.delay = (int)d;
                free(blob);
                blob = got;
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

int gdl_net_start(void)
{
    const char *m = setting("GDL_NET", "off");
    int r;

    refused = REFUSED_NONE;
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
    relay_only = atoi(setting("GDL_NET_RELAY_ONLY", "0")) != 0;
    drop_punch = atoi(setting("GDL_NET_DROP_PUNCH", "0")) != 0;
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
        const char *wl = setting("GDL_NET_WAITLOG", "");
        if (wait_log)
            fclose(wait_log);
        wait_log = wl[0] ? fopen(wl, "w") : NULL;
    }
    desync_stop = SDL_strcasecmp(setting("GDL_NET_DESYNC", "stop"), "log") != 0;
    snprintf(report_dir, sizeof(report_dir), "%s", gdl_xapi_user_dir());
    {
        char ds[48];
        snprintf(ds, sizeof(ds), delay_auto ? "delay from the pings" : "delay %u frames", delay);
        say("%s, build %s, protocol %u, %s, timeout %u s", m, GDL_NET_BUILD, (unsigned)NETW_PROTO, ds,
            (unsigned)(timeout_us / 1000000u));
    }
    memset(&lobby, 0, sizeof(lobby));
    for (int i = 0; i < PORTS; i++)
        lobby.ping[i] = -1;
    lobby.delay_auto = delay_auto;
    lobby.delay = delay_auto ? 0 : (int)delay;
    gdl_net_configure(mode);
    /* Online: GDL_NET=host-online or join-online (the room's code in
     * GDL_NET_ROOM), or the start screen's gdl_net_set_online. */
    if (!online_room && strstr(m, "online"))
        online_room = mode == 1 ? "" : setting("GDL_NET_ROOM", "");
    online = online_room != NULL;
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
        const char *srv = setting("GDL_NET_SERVER", "");
        size_t k;
        if (!*srv || resolve_server(srv, &server_addr) != 0) {
            say(*srv ? "the server %s can't be found; online play off" :
                       "online play needs the server's address ([net] server = host:port in gdl.ini)", srv);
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
        if (mode == 1)
            r = host_lobby(atoi(setting("GDL_NET_PLAYERS", "0")));
        else
            r = join_lobby(setting("GDL_NET_ADDRESS", "auto"));
    }
    online_room = NULL;
    if (r == 0 && active)
        return 0;
    online_leave();
    online = 0;
    close_sock(sock);
    sock = BAD_SOCK;
    memset(peers, 0, sizeof(peers));
    mode = 0;
    active = 0;
    gdl_net_configure(0);
    if (r == 1) {
        say("left the lobby");
        return 1;
    }
    say("playing alone");
    return 0;
}
