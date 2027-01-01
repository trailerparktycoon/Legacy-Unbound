/* net_packets: what net.c does with packets that lie (docs/online.md,
 * "Hardening"): a host whose saves are no saves, a packet in another
 * player's name, sizes, frames and text no game sends, a flood, a host that
 * goes silent in a live copy, a clock past 64 bits. net.c is built in whole,
 * with its socket calls, its clock and its events replaced: packets go in by
 * hand, and time passes only as the test says. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET TestSock;
#else
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
typedef int TestSock;
#endif

#include "gdl_net.h"
#include "gdl_platform.h"

#include <SDL.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"

/* The clock: a counter in nanoseconds, as Linux's and Android's. */
static uint64_t t_ns = 1000000000u;

static uint64_t t_counter(void)
{
    return t_ns;
}

static uint64_t t_freq(void)
{
    return 1000000000u;
}

static void t_delay(Uint32 ms)
{
    t_ns += (uint64_t)ms * 1000000u;
}

static int t_poll(void)
{
    return 1;
}

/* The wire: what waits for the console, and who answers what it sends. */
typedef struct {
    unsigned char b[1400];
    size_t n;
    struct sockaddr_in from;
} Packet;

static Packet t_queue[256];
static unsigned t_in, t_out;
static unsigned long t_flood, t_read; /* a flood's packets left; the datagrams read */
static unsigned long t_empty;         /* waits with nothing to read */
static void (*t_answer)(const unsigned char *b, size_t n, const struct sockaddr_in *to);

static void t_give(const struct sockaddr_in *from, const void *b, size_t n)
{
    Packet *p = &t_queue[t_in++ % 256];
    memcpy(p->b, b, n);
    p->n = n;
    p->from = *from;
}

static int t_select(int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *tv)
{
    (void)n;
    (void)r;
    (void)w;
    (void)e;
    if (t_in != t_out || t_flood)
        return 1;
    t_ns += (uint64_t)tv->tv_sec * 1000000000u + (uint64_t)tv->tv_usec * 1000u;
    if (++t_empty > 200000) {
        fprintf(stderr, "net_packets: a wait that never ends\n");
        exit(1);
    }
    return 0;
}

static int t_recvfrom(TestSock s, char *b, int n, int flags, struct sockaddr *from, socklen_t *fl)
{
    struct sockaddr_in a;

    (void)s;
    (void)flags;
    if (t_in != t_out) {
        Packet *p = &t_queue[t_out++ % 256];
        t_read++;
        n = (size_t)n < p->n ? n : (int)p->n;
        memcpy(b, p->b, (size_t)n);
        memcpy(from, &p->from, sizeof(p->from));
        *fl = sizeof(p->from);
        return n;
    }
    if (!t_flood)
        return -1;
    t_flood--;
    t_read++;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    memcpy(from, &a, sizeof(a));
    *fl = sizeof(a);
    memset(b, 'x', 20);
    return 20;
}

static int t_sendto(TestSock s, const char *b, int n, int flags, const struct sockaddr *to, socklen_t tl)
{
    struct sockaddr_in a;

    (void)s;
    (void)flags;
    (void)tl;
    memcpy(&a, to, sizeof(a));
    if (t_answer)
        t_answer((const unsigned char *)b, (size_t)n, &a);
    return n;
}

#define SDL_GetPerformanceCounter t_counter
#define SDL_GetPerformanceFrequency t_freq
#define SDL_Delay t_delay
#define gdl_platform_poll t_poll
#define select t_select
#define recvfrom(s, b, n, f, a, l) t_recvfrom(s, (char *)(b), (int)(n), f, a, l)
#define sendto(s, b, n, f, a, l) t_sendto(s, (const char *)(b), (int)(n), f, a, l)
#ifndef GDL_NET_BUILD
#define GDL_NET_BUILD "test"
#endif
#include "../net.c"

#define KEY 0x1122334455667788ull

static struct sockaddr_in addr(unsigned last, unsigned port)
{
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(0x7F000000u | last);
    a.sin_port = htons((uint16_t)port);
    return a;
}

/* A console in a session of players 1 to 3, at the start's frames. */
static void session(int as_mode, int is_online)
{
    memset(peers, 0, sizeof(peers));
    memset(links, 0, sizeof(links));
    memset(merged, 0, sizeof(merged));
    t_in = t_out = 0;
    t_flood = 0;
    t_answer = NULL;
    sock = 0;
    online = is_online;
    mode = as_mode;
    active = 1;
    host_port = host_place = term = 0;
    key = room_key = KEY;
    delay = 2;
    start_mask = 7;
    local_port = mode == 1 ? 0 : 1;
    my_peer = room_peer = (unsigned)local_port;
    room_state = online;
    room_handle = 7;
    server_addr = addr(9, 9000);
    host_addr = addr(1, 5000);
    if (online)
        stand_in(&host_addr, 0);
    final_through = own_through = input_through = host_acked = delay;
    for (uint32_t f = 0; f <= delay; f++) {
        merged[f].frame = f;
        merged[f].final = 1;
        merged[f].mask = start_mask;
    }
    for (int i = 1; i < 3; i++) {
        peers[i].used = 1;
        peers[i].have_through = peers[i].acked = delay;
        peers[i].heard_us = now_us();
        peers[i].addr = addr((unsigned)i + 1, 5000u + (unsigned)i);
        if (online)
            stand_in(&peers[i].addr, (unsigned)i);
    }
    host_heard_us = now_us();
}

/* From the room's place `place`, through the server, this packet. */
static void relayed(unsigned place, const Buf *o)
{
    unsigned char b[NETW_MAX];
    b[0] = 'R';
    b[1] = 7;
    b[2] = 0;
    b[3] = (unsigned char)place;
    memcpy(b + NETW_RELAY_PREFIX, o->b, o->n);
    t_give(&server_addr, b, o->n + NETW_RELAY_PREFIX);
}

static int next_packet(Buf *in, NetHeader *h, struct sockaddr_in *from)
{
    return recv_one(in, h, from, 0);
}

/* The time since the machine started, past 5.1 hours of nanoseconds. */
static void test_clock(void)
{
    uint64_t was = t_ns, a, b;

    CHECK_EQ(gdl_ticks_us(20000ull * 1000000000u + 1500u, 1000000000u), 20000000001ll);
    CHECK_EQ(gdl_ticks_us(3000000ull * 10000000u + 15u, 10000000u), 3000000000001ll); /* Windows: 35 days */
    t_ns = UINT64_MAX / 1000000u - 1000000000u; /* a second before the product passes 64 bits */
    a = now_us();
    t_ns += 2000000000u;
    b = now_us();
    CHECK_EQ(b - a, 2000000);
    t_ns = was;
}

/* Online, a packet is its sender's, whoever its header says. */
static void test_sender(void)
{
    Buf in, o;
    NetHeader h;
    struct sockaddr_in from;

    session(1, 1);
    netw_header(&o, T_BYE, 1, KEY); /* player 3 says player 2 leaves */
    p8(&o, NETW_BYE_LEFT);
    relayed(2, &o);
    CHECK_EQ(next_packet(&in, &h, &from), -2);
    netw_header(&o, T_MERGED, 1, KEY); /* and that player 2 is the host now */
    p32(&o, 0);
    p32(&o, UINT32_MAX);
    p8(&o, 0);
    p8(&o, 1u << 4);
    p16(&o, 0);
    p32(&o, 0);
    p8(&o, 0);
    relayed(2, &o);
    CHECK_EQ(next_packet(&in, &h, &from), -2);
    netw_header(&o, T_BYE, 1, KEY); /* player 2 itself */
    p8(&o, NETW_BYE_LEFT);
    relayed(1, &o);
    CHECK_EQ(next_packet(&in, &h, &from), 1);
    CHECK_EQ(peer_of(&h, &from), 1);
    netw_header(&o, T_HELLO, NETW_NO_PEER, 0); /* a console that has no port yet */
    relayed(3, &o);
    CHECK_EQ(next_packet(&in, &h, &from), 1);
    CHECK_EQ(ntohl(from.sin_addr.s_addr), 4);

    /* A room whose host is at place 3: its port is 0 all the same, and
     * place 1's console is player 3. */
    session(2, 1);
    host_place = 2;
    netw_header(&o, T_PING, 0, KEY);
    relayed(2, &o);
    CHECK_EQ(next_packet(&in, &h, &from), 1);
    CHECK_EQ(ntohl(from.sin_addr.s_addr), 1);
    relayed(0, &o);
    CHECK_EQ(next_packet(&in, &h, &from), -2);
    netw_header(&o, T_PEERPADS, 2, KEY);
    relayed(0, &o);
    CHECK_EQ(next_packet(&in, &h, &from), 1);
    CHECK_EQ(ntohl(from.sin_addr.s_addr), 3);
}

/* A host that isn't one: in, then saves of our making and the start. */
static const unsigned char *evil_set;
static uint32_t evil_len, evil_start;
static int evil_late, evil_sent;

static void evil_host(const unsigned char *b, size_t n, const struct sockaddr_in *to)
{
    static const char sim[] = "x=\x1b[2J\n\x80";
    Buf o;

    if (n < NETW_HEADER || memcmp(b, "GDLN", 4) != 0)
        return;
    if (b[5] == T_HELLO) {
        netw_header(&o, T_WELCOME, 0, KEY);
        p8(&o, 3);
        p8(&o, sizeof(sim) - 1);
        pbytes(&o, sim, sizeof(sim) - 1);
        t_give(to, o.b, o.n);
        netw_header(&o, T_BLOB, 0, KEY);
        p32(&o, evil_len);
        p16(&o, 0);
        p16(&o, 1);
        p16(&o, evil_len);
        pbytes(&o, evil_set, evil_len);
        t_give(to, o.b, o.n);
    } else if (b[5] == T_BLOBACK && !evil_sent++) {
        netw_header(&o, evil_late ? T_LATE : T_START, 0, KEY);
        p8(&o, 2);
        p8(&o, 1);
        p64(&o, fnv(0xCBF29CE484222325ull, evil_set, evil_start));
        p8(&o, 1);
        p8(&o, 4);
        p8(&o, 1);
        p8(&o, 1);
        if (evil_late)
            p32(&o, evil_start);
        t_give(to, o.b, o.n);
    }
}

static void join_evil(const unsigned char *set, uint32_t len, uint32_t start, int late_join)
{
    evil_set = set;
    evil_len = len;
    evil_start = start;
    evil_late = late_join;
    evil_sent = 0;
    t_in = t_out = 0;
    t_empty = 0;
    t_answer = evil_host;
    gdl_config.net = 2;
    CHECK_EQ(gdl_net_start(), 0);
    CHECK_EQ(evil_sent > 0, 1);
    CHECK(!gdl_net_active());
    t_answer = NULL;
}

/* A join that fails leaves nothing behind: not the host's saves in place of
 * this console's own, not a buffer as short as what came, not its port. */
static void test_failed_join(void)
{
    static const unsigned char one[1] = {0};
    unsigned char set[GDL_STORE_HEAD + 1];
    const unsigned char *recs[4] = {0};
    int nrecs[4] = {0};
    size_t n;

    join_evil(one, 1, 1, 0);
    CHECK(blob == NULL);
    CHECK_EQ(gdl_net_local_port(), 0);
    CHECK_EQ(gdl_store_active(), 0);
    for (const char *c = sim_session; *c; c++)
        CHECK(*c >= 32 && *c < 127);
    /* It hosts next: a set of its own, in a buffer that holds one. */
    if (blob == NULL) {
        memset(peers, 0, sizeof(peers));
        CHECK_EQ(make_blob(), 0);
        CHECK(blob_len >= GDL_STORE_HEAD);
        CHECK(gdl_store_active());
        gdl_store_end();
        free(blob);
        blob = NULL;
    }

    /* Mid-game: the start's set is whole, what follows it isn't. */
    n = gdl_store_assign(set, NULL, 1, recs, nrecs);
    CHECK_EQ(n, GDL_STORE_HEAD);
    set[n] = 1; /* a player's characters, that aren't there */
    join_evil(set, (uint32_t)n + 1, (uint32_t)n, 1);
    CHECK_EQ(gdl_store_active(), 0);
    CHECK_EQ(late_list_n, 0);
    CHECK(blob == NULL);
}

static int leave_lobby(const GdlNetLobby *l)
{
    (void)l;
    return GDL_NET_CANCEL;
}

/* The host is player 1, whatever a join before made this console. */
static void test_host_port(void)
{
    session(2, 0);
    active = 0;
    mode = 1;
    local_port = 3;
    gdl_net_lobby_hook = leave_lobby;
    CHECK_EQ(host_lobby(0), 1);
    gdl_net_lobby_hook = NULL;
    CHECK_EQ(gdl_net_local_port(), 0);
}

/* Text from another console, before it is on screen and in the log. */
static void test_text(void)
{
    static const char what[] = "GDL_\x1b[31m\n=\x07on";
    struct sockaddr_in a = addr(1, 5000);
    const char *line = NULL;
    Buf o;

    session(2, 0);
    active = 0;
    netw_header(&o, T_REJECT, 0, 0);
    p8(&o, NETW_REJECT_SETTING);
    p8(&o, sizeof(what) - 1);
    pbytes(&o, what, sizeof(what) - 1);
    t_give(&a, o.b, o.n);
    CHECK_EQ(join_lobby("127.0.0.1:5000"), -1);
    CHECK(gdl_net_refused(&line) != NULL && line && strstr(line, "GDL__[31m_ is _on on the host") != NULL);
    for (const char *c = line; c && *c; c++)
        CHECK(*c >= 32 && *c < 127);
}

/* A takeover waits for the frames the others say they have: not for ones
 * nobody can have. */
static void test_takeover_answer(void)
{
    struct sockaddr_in a = addr(3, 5002);

    session(2, 0);
    mig.on = 1;
    mig.cand = local_port;
    mig.acked = 0;
    for (int k = 0; k < 2; k++) {
        Buf in, o;
        NetHeader h;
        struct sockaddr_in from;
        netw_header(&o, T_MIGRATE, 2, KEY);
        p8(&o, NETW_MIGRATE_ACK);
        p8(&o, 1); /* the term claimed, the host it replaces */
        p8(&o, 0);
        p32(&o, k ? final_through + 3 : final_through + 100000);
        p8(&o, 0);
        p32(&o, 0);
        p32(&o, UINT32_MAX);
        p32(&o, 0);
        p8(&o, 0);
        t_give(&a, o.b, o.n);
        CHECK_EQ(next_packet(&in, &h, &from), 1);
        join_packet(&in, &h, &from);
        CHECK_EQ(mig.acked, k ? 1u << 2 : 0);
    }
    mig_reset();
}

/* A live copy: a digest longer than any game's gets no memory. */
static void test_copy_sizes(void)
{
    static const uint32_t len[2] = {200u << 20, 150u << 10};

    session(1, 0);
    cp.open = 1;
    cp.serial = 5;
    cp.targets = 1u << 1;
    for (int k = 0; k < 2; k++) {
        static const unsigned char chunk[NETW_CHUNK] = {1};
        Buf in, o;
        NetHeader h;
        struct sockaddr_in from;
        netw_header(&o, T_PAGEHASH, 1, KEY);
        p8(&o, 5);
        p32(&o, len[k]);
        p32(&o, 0);
        pbytes(&o, chunk, sizeof(chunk));
        t_give(&peers[1].addr, o.b, o.n);
        CHECK_EQ(next_packet(&in, &h, &from), 1);
        host_packet(&in, &h, &from);
        CHECK_EQ(cph[1].hashes.known, k);
        CHECK_EQ(cph[1].hashes.len, k ? len[k] : 0);
    }
    copy_in_free(&cph[1].hashes);
    cp.open = 0;
}

/* A flood: a pass reads its share and goes on with its work. */
static void test_flood(void)
{
    session(2, 0);
    t_read = 0;
    t_flood = 100000;
    join_recv_all();
    CHECK(t_read > 0 && t_read <= 5000);
    t_flood = 0;
}

static jmp_buf t_ended;
static char t_line[128];

static void on_end(const char *title, const char *line)
{
    (void)title;
    snprintf(t_line, sizeof(t_line), "%s", line);
    longjmp(t_ended, 1);
}

/* A host gone in the middle of a live copy: given up at the session's
 * timeout, as anywhere else. */
static void test_copy_host_gone(void)
{
    static uint64_t from_us;

    session(2, 0);
    timeout_us = 20000000u;
    mesh_on = 0;
    cp.seen = cp.serial = 6;
    cp.targets = 1u << 2; /* to another console: this one waits */
    cp.resumed = 0;
    gdl_net_end_hook = on_end;
    t_empty = 0;
    from_us = now_us();
    if (setjmp(t_ended) == 0) {
        copy_join(final_through, 1);
        CHECK(0); /* it never ends by itself */
    }
    CHECK(now_us() - from_us > 15000000u);
    CHECK(now_us() - from_us < 25000000u);
    CHECK(strstr(t_line, "Nothing came from the host") != NULL);
    gdl_net_end_hook = NULL;
}

#define USER_DIR "net_packets_user"

static void set_env(char *name_value)
{
#ifdef _WIN32
    _putenv(name_value);
#else
    putenv(name_value);
#endif
}

int main(void)
{
    int r;

    /* A user folder of its own, in the build folder, and one machine only. */
    gdl_host_remove_tree(USER_DIR);
    set_env("GDL_USER_DIR=" USER_DIR);
    set_env("GDL_NET_BIND=127.0.0.1");
    set_env("GDL_NET_ADDRESS=127.0.0.1:5000");
    set_env("GDL_NET_MESH=0");
    gdl_config.headless = 1;

    test_clock();
    test_sender();
    test_failed_join();
    test_host_port();
    test_text();
    test_takeover_answer();
    test_copy_sizes();
    test_flood();
    test_copy_host_gone();
    active = 0;
    gdl_host_remove_tree(USER_DIR);
    r = check_result("net_packets");
    fflush(stdout);
    return r;
}
