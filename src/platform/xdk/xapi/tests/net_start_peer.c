/* The other console for test_net_start.c, and net.c itself, compiled in
 * here with its clock in the test's hands: the host gives a joiner that
 * went silent 30 s. A file of its own, as net.c brings windows.h on
 * Windows, which can't meet xdk/xapi.h. The other console is played from
 * the lobby hook, which net.c calls on every pass, over loopback. */
#include <SDL.h>
#include <stdint.h>

static uint64_t ahead_us;
#define SDL_GetPerformanceCounter() (SDL_GetPerformanceCounter() + ahead_us * SDL_GetPerformanceFrequency() / 1000000u)
#include "../net.c"

#include "net_start_peer.h"

#define PAL_KEY 0x1122334455667788ull

void peer_setenv(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

static struct {
    sock_t s;
    struct sockaddr_in at; /* the console under test */
    int how;               /* PEER_* */
    unsigned port;         /* its player port */
    uint64_t key;
    int silent;
    unsigned char up[UP_MAX]; /* a console's characters, "GDLU" and all */
    uint32_t up_len, up_next, up_chunks;
    unsigned char set[LATE_MAX]; /* the saves the host sends */
    uint32_t len, start_len, next, chunks;
} pal = {.s = BAD_SOCK};

static void pal_header(Buf *o, unsigned type)
{
    netw_header(o, type, pal.key ? pal.port : NETW_NO_PEER, pal.key);
}

static void pal_send(const Buf *o)
{
    sendto(pal.s, (const char *)o->b, (int)o->n, 0, (const struct sockaddr *)&pal.at, sizeof(pal.at));
}

static int pal_recv(Buf *in, NetHeader *h)
{
    static unsigned char raw[2048];

    for (;;) {
        struct sockaddr_in from;
        struct timeval now = {0, 0};
        socklen_t fl = sizeof(from);
        fd_set fds;
        int n;
        FD_ZERO(&fds);
        FD_SET(pal.s, &fds);
        if (select((int)pal.s + 1, &fds, NULL, NULL, &now) <= 0)
            return 0;
        n = (int)recvfrom(pal.s, (char *)raw, sizeof(raw), 0, (struct sockaddr *)&from, &fl);
        if (n <= 0)
            return 0;
        if (netw_parse(in, raw, (size_t)n, h) != 1)
            continue;
        pal.at = from;
        return 1;
    }
}

/* A socket on 127.0.0.1; its port in *port. */
static sock_t pal_open(uint16_t *port)
{
    struct sockaddr_in a;
    socklen_t al = sizeof(a);
    sock_t s;

    sock_up();
    s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    parse_ip("127.0.0.1", &a, 0);
    a.sin_port = 0;
    if (s == BAD_SOCK || bind(s, (struct sockaddr *)&a, sizeof(a)) != 0 ||
        getsockname(s, (struct sockaddr *)&a, &al) != 0) {
        fprintf(stderr, "no socket on 127.0.0.1\n");
        exit(1);
    }
    *port = ntohs(a.sin_port);
    return s;
}

/* Chunk c of data (T_CHARS, T_BLOB). */
static void pal_chunk(unsigned type, const unsigned char *data, uint32_t len, uint32_t c)
{
    uint32_t off = c * CHUNK, n = len - off < CHUNK ? len - off : CHUNK;
    Buf o;

    pal_header(&o, type);
    p32(&o, len);
    p16(&o, c);
    p16(&o, (len + CHUNK - 1) / CHUNK);
    p16(&o, n);
    pbytes(&o, data + off, n);
    pal_send(&o);
}

/* A joiner: in, ready, its characters sent; then it takes the saves and
 * the game starts, or it goes silent as they come. */
static int joiner(const GdlNetLobby *l)
{
    NetHeader h;
    Buf in, o;

    (void)l;
    if (pal.silent)
        return GDL_NET_KEEP;
    while (pal_recv(&in, &h)) {
        if (h.type == T_WELCOME) {
            pal.key = h.key;
            pal.port = g8(&in);
        } else if (h.type == T_CHARSACK) {
            pal.up_next = g16(&in);
        } else if (h.type == T_BLOB && pal.how == PEER_LOST) {
            pal.silent = 1;
            ahead_us += 31000000u;
            return GDL_NET_KEEP;
        } else if (h.type == T_BLOB) {
            uint32_t c;
            g32(&in);
            c = g16(&in);
            pal.next += c == pal.next;
            pal_header(&o, T_BLOBACK);
            p16(&o, pal.next);
            pal_send(&o);
        }
    }
    if (!pal.key) {
        pal_header(&o, T_HELLO);
        p8(&o, (unsigned)strlen(GDL_NET_BUILD));
        pbytes(&o, GDL_NET_BUILD, strlen(GDL_NET_BUILD));
        p8(&o, (unsigned)strlen(sim_session));
        pbytes(&o, sim_session, strlen(sim_session));
        pal_send(&o);
        return GDL_NET_KEEP;
    }
    pal_header(&o, T_READY);
    p8(&o, 1);
    pal_send(&o);
    if (pal.up_next < pal.up_chunks)
        pal_chunk(T_CHARS, pal.up, pal.up_len, pal.up_next);
    return GDL_NET_KEEP;
}

/* The saves the host sends: its own characters and, in a start, the
 * joiner's; to a console joining mid-game (PEER_LOST), its characters are
 * missing from what follows them, so that console refuses the start. */
static void host_set(const unsigned char *recs, int n)
{
    const unsigned char *r[4] = {recs, pal.up + 5, NULL, NULL};
    int nr[4] = {n, pal.up[4], 0, 0};

    pal.start_len = (uint32_t)gdl_store_assign(pal.set, NULL, pal.how == PEER_LOST ? 1u : 3u, r, nr);
    pal.len = pal.start_len;
    if (pal.how == PEER_LOST) {
        static const unsigned char tail[11] = {1, 1, 5, 0, 0, 0, 'G', 'D', 'L', 'U', 0};
        memcpy(pal.set + pal.len, tail, sizeof(tail));
        pal.len += (uint32_t)sizeof(tail);
    }
    pal.chunks = (pal.len + CHUNK - 1) / CHUNK;
}

static const unsigned char *host_recs;
static int host_nrecs;

/* A host: lets the console in, takes its characters, sends the saves,
 * then the start. */
static int host(const GdlNetLobby *l)
{
    NetHeader h;
    Buf in, o;

    (void)l;
    while (pal_recv(&in, &h)) {
        if (h.type == T_HELLO) {
            pal_header(&o, T_WELCOME);
            p8(&o, 1);
            p8(&o, 0);
            pal_send(&o);
        } else if (h.type == T_CHARS) {
            uint32_t total = g32(&in), c = g16(&in), cn = g16(&in), len = g16(&in);
            if (c == pal.up_next && total <= sizeof(pal.up) && len <= in.left) {
                memcpy(pal.up + (size_t)c * CHUNK, in.r, len);
                if (++pal.up_next == cn)
                    host_set(host_recs, host_nrecs);
            }
            pal_header(&o, T_CHARSACK);
            p16(&o, pal.up_next);
            pal_send(&o);
        } else if (h.type == T_BLOBACK) {
            pal.next = g16(&in);
        }
    }
    if (pal.len && pal.next < pal.chunks) {
        pal_chunk(T_BLOB, pal.set, pal.len, pal.next);
    } else if (pal.len) {
        pal_header(&o, pal.how == PEER_LOST ? T_LATE : T_START);
        p8(&o, 2); /* the delay */
        p8(&o, 3); /* players 1 and 2 */
        p64(&o, fnv(0xCBF29CE484222325ull, pal.set, pal.start_len));
        p8(&o, 0); /* lockstep */
        p8(&o, 1);
        p8(&o, 1); /* medium, the shots pass */
        p8(&o, 0);
        if (pal.how == PEER_LOST)
            p32(&o, pal.start_len);
        pal_send(&o);
    }
    return GDL_NET_KEEP;
}

static int run(int m, int (*hook)(const GdlNetLobby *))
{
    int r;

    gdl_net_configure(m);
    gdl_net_lobby_hook = hook;
    r = gdl_net_start();
    gdl_net_lobby_hook = NULL;
    close_sock(pal.s);
    pal.s = BAD_SOCK;
    return r == 0 && gdl_net_active();
}

int peer_run_host(int how, const unsigned char *recs, int n)
{
    uint16_t port;
    char a[16];

    memset(&pal, 0, sizeof(pal));
    pal.how = how;
    memcpy(pal.up, "GDLU", 4);
    pal.up[4] = (unsigned char)n;
    memcpy(pal.up + 5, recs, (size_t)n * GDL_CHAR_RECORD);
    pal.up_len = 5u + (uint32_t)n * GDL_CHAR_RECORD;
    pal.up_chunks = (pal.up_len + CHUNK - 1) / CHUNK;
    close_sock(pal_open(&port)); /* a port that is free, for the host */
    snprintf(a, sizeof(a), "%u", (unsigned)port);
    peer_setenv("GDL_NET_PORT", a);
    peer_setenv("GDL_NET_PLAYERS", "2");
    parse_ip("127.0.0.1", &pal.at, port);
    pal.s = pal_open(&port);
    return run(1, joiner);
}

int peer_run_join(int how, const unsigned char *recs, int n)
{
    uint16_t port;
    char a[32];

    memset(&pal, 0, sizeof(pal));
    pal.how = how;
    pal.key = PAL_KEY;
    host_recs = recs;
    host_nrecs = n;
    pal.s = pal_open(&port);
    snprintf(a, sizeof(a), "127.0.0.1:%u", (unsigned)port);
    peer_setenv("GDL_NET_ADDRESS", a);
    return run(2, host);
}
