/* The console that took a host's place, the server, and net.c itself for
 * test_net_moved.c. A file of its own, as net.c brings windows.h on
 * Windows, which can't meet xdk/xapi.h. net.c's state is one console's, so
 * the new host runs in a second process; what the server does between the
 * two (server/relay.go) is here, in the host's loop. */
#include <stdint.h>

static uint64_t moved_clock_frame(void);
#define gdl_clock_frame moved_clock_frame
#include "../net.c"

#include "gdl_charrec.h"
#include "net_moved_peer.h"

#ifdef _WIN32
#include <process.h>
#else
#include <signal.h>
#include <sys/wait.h>
#endif

#define ROOM_KEY 0x1122334455667788ull
#define ROOM_HANDLE 7
#define ROOM_CODE "HANDED"
#define HOST_PLACE 1 /* player 2 took over from player 1 */

static uint64_t frame_now;

static uint64_t moved_clock_frame(void)
{
    return frame_now;
}

void moved_setenv(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

/* The server ------------------------------------------------------------- */

static struct {
    sock_t s;
    struct sockaddr_in host, joiner;
    int place; /* the joiner's in the room */
} srv = {.s = BAD_SOCK};

static void srv_send(const struct sockaddr_in *to, unsigned type, const Buf *in)
{
    unsigned char b[128] = {'G', 'D', 'L', 'S', S_VERSION, (unsigned char)type};
    memcpy(b + 6, in->b, in->n);
    sendto(srv.s, (const char *)b, (int)(6 + in->n), 0, (const struct sockaddr *)to, sizeof(*to));
}

/* JOIN: each side gets the other's address, and the joiner hears that the
 * room's host is at place HOST_PLACE now. */
static void srv_join(const struct sockaddr_in *from)
{
    Buf o;

    srv.joiner = *from;
    memset(&o, 0, sizeof(o));
    o.lim = 64;
    p16(&o, ROOM_HANDLE);
    p8(&o, (unsigned)srv.place);
    put_addr(&o, from);
    put_addr(&o, from);
    srv_send(&srv.host, S_JOINED, &o);
    memset(&o, 0, sizeof(o));
    o.lim = 64;
    p16(&o, ROOM_HANDLE);
    p8(&o, (unsigned)srv.place);
    p64(&o, ROOM_KEY);
    pbytes(&o, ROOM_CODE, 6);
    put_addr(&o, &srv.host);
    put_addr(&o, &srv.host);
    p8(&o, HOST_PLACE);
    srv_send(from, S_PEER, &o);
}

/* What came: a JOIN answered, a relayed packet passed on. The joiner's
 * wait until the two have a direct path: it has heard from its host as
 * player 2 by then, and takes nothing from player 1 any more. */
static void srv_pass(void)
{
    unsigned char b[2048];
    struct sockaddr_in from;
    socklen_t fl = sizeof(from);
    int n;

    while ((n = (int)recvfrom(srv.s, (char *)b, sizeof(b), 0, (struct sockaddr *)&from, &fl)) > 0) {
        int host = same_addr(&from, &srv.host);
        if (n >= 6 && memcmp(b, "GDLS", 4) == 0) {
            if (!host && b[5] == S_JOIN)
                srv_join(&from);
        } else if (n > NETW_RELAY_PREFIX && b[0] == 'R' && (host || links[srv.place].path == GDL_NET_PATH_DIRECT)) {
            const struct sockaddr_in *to = host ? &srv.joiner : &srv.host;
            b[3] = (unsigned char)(host ? HOST_PLACE : srv.place);
            sendto(srv.s, (const char *)b, n, 0, (const struct sockaddr *)to, sizeof(*to));
        }
        fl = sizeof(from);
    }
}

/* The console that took over ----------------------------------------------- */

static uint32_t records(unsigned char *u, const char *name, unsigned seat)
{
    static unsigned char c[GDL_CHAR_SIZE];

    memset(c, 0, sizeof(c));
    memcpy(c, name, strlen(name));
    memcpy(u, "GDLU", 4);
    u[4] = 1;
    gdl_char_pack(u + 5, c, seat, 0);
    return 5 + GDL_CHAR_RECORD;
}

/* Player 2's console (no characters of its own) in a game that players 1
 * and 2 started, player 3 joined and dropped from, and player 1 has just
 * left: net.c's own takeover from there. 0, or -1. */
static int take_over(void)
{
    static unsigned char first[UP_MAX], third[UP_MAX], mine[UP_MAX];
    const unsigned char *recs[PORTS] = {first + 5, mine, NULL, NULL};
    int nrecs[PORTS] = {1, gdl_store_mine(HOST_PLACE, mine), 0, 0};

    gdl_net_configure(2);
    mode = 2;
    online = 1;
    local_port = HOST_PLACE;
    my_peer = room_peer = HOST_PLACE;
    key = room_key = ROOM_KEY;
    room_handle = ROOM_HANDLE;
    room_state = 1;
    timeout_us = 20000000u;
    delay = 2;
    gdl_net_rollback_window = 4;
    sess_difficulty = sess_mp = 1;
    room_set.max_players = PORTS;
    start_mask = 3;
    stand_in(&host_addr, 0);
    sim_start();
    snprintf(sim_session, sizeof(sim_session), "%s", sim_here);
    records(first, "FIRST", 0);
    blob = (unsigned char *)malloc(GDL_STORE_MAX);
    blob_len = (uint32_t)gdl_store_assign(blob, NULL, start_mask, recs, nrecs);
    blob_chunks = (blob_len + CHUNK - 1) / CHUNK;
    blob_hash = fnv(0xCBF29CE484222325ull, blob, blob_len);
    if (gdl_store_load(blob, blob_len, HOST_PLACE) != 0)
        return -1;
    begin_session();
    if (late_pend_set(2, third, records(third, "ALICE", 2)) != 0)
        return -1;
    for (uint32_t f = final_through + 1; f <= MOVED_LAST; f++) {
        Merged *m = slot(f);
        memset(m, 0, sizeof(*m));
        m->frame = f;
        m->final = 1;
        m->mask = f >= 50 && f <= MOVED_SAVE + 50 ? 7 : 3;
        if (f == MOVED_SAVE)
            m->pad[2].buttons = 0x0010; /* START: moved_saves */
        final_through = f;
        late_seats_in(); /* player 3's characters at its first frame */
        log_finals();
    }
    own_through = input_through = host_acked = final_through;
    frame_now = final_through;
    mig_become_host(0);
    return 0;
}

int moved_host(const char *mode_name)
{
    struct sockaddr_in a;
    socklen_t al = sizeof(a);
    uint64_t end = now_us() + 60000000u;

    srv.place = strcmp(mode_name, "back") == 0 ? 2 : 3;
    sock_up();
    parse_ip(getenv("GDL_NET_SERVER"), &server_addr, 0);
    if (open_socket(ntohs(server_addr.sin_port)) != 0) {
        say("the test's server has no socket");
        return 1;
    }
    srv.s = sock;
    if (open_socket(0) != 0 || getsockname(sock, (struct sockaddr *)&a, &al) != 0)
        return 1;
    srv.host = a;
    if (take_over() != 0) {
        say("the test's saves don't check out");
        return 1;
    }
    room_set.locked = strcmp(mode_name, "closed") == 0;
    while (now_us() < end) {
        Buf in;
        NetHeader h;
        struct sockaddr_in from;

        srv_pass();
        while (recv_one(&in, &h, &from, 0) != 0)
            if (h.proto == NETW_PROTO)
                host_packet(&in, &h, &from);
        late_tick();
        SDL_Delay(1);
    }
    return 1;
}

/* The console that wants in ------------------------------------------------- */

#ifdef _WIN32
static intptr_t other = -1;
#else
static pid_t other = -1;
#endif

void moved_start(const char *exe, const char *mode_name)
{
    struct sockaddr_in a;
    socklen_t al = sizeof(a);
    char s[48];

    snprintf(s, sizeof(s), "host-%s", mode_name);
    moved_setenv("GDL_NET_BIND", "127.0.0.1");
    /* A port that is free, for the server. */
    sock_up();
    if (open_socket(0) != 0 || getsockname(sock, (struct sockaddr *)&a, &al) != 0) {
        fprintf(stderr, "no socket on 127.0.0.1\n");
        exit(1);
    }
    close_sock(sock);
    sock = BAD_SOCK;
    {
        char where[32];
        snprintf(where, sizeof(where), "127.0.0.1:%u", (unsigned)ntohs(a.sin_port));
        moved_setenv("GDL_NET_SERVER", where);
    }
#ifdef _WIN32
    other = _spawnl(_P_NOWAIT, exe, "xapi_net_moved", s, NULL);
#else
    other = fork();
    if (other == 0) {
        execl(exe, exe, s, (char *)NULL);
        _exit(127);
    }
#endif
    if (other == -1) {
        fprintf(stderr, "%s doesn't start\n", exe);
        exit(1);
    }
}

void moved_stop(void)
{
#ifdef _WIN32
    TerminateProcess((HANDLE)other, 0);
    WaitForSingleObject((HANDLE)other, INFINITE);
    CloseHandle((HANDLE)other);
#else
    kill(other, SIGKILL);
    waitpid(other, NULL, 0);
#endif
}

static uint64_t gave_up;

static int give_up(const GdlNetLobby *l)
{
    (void)l;
    return now_us() > gave_up ? GDL_NET_CANCEL : GDL_NET_KEEP;
}

int moved_join(void)
{
    int r;

    moved_setenv("GDL_NET", "join-online");
    moved_setenv("GDL_NET_ROOM", ROOM_CODE);
    gdl_net_configure(2);
    gave_up = now_us() + 10000000u;
    gdl_net_lobby_hook = give_up;
    r = gdl_net_start();
    gdl_net_lobby_hook = NULL;
    if (r == 0 && gdl_net_active())
        return 1;
    return now_us() > gave_up ? -1 : 0;
}

int moved_frame(unsigned n)
{
    frame_now = n;
    gdl_net_frame();
    return !cu.go;
}

int moved_saves(int port)
{
    GdlNetPad p;

    gdl_net_port_state(port, &p);
    return (p.buttons & 0x0010) != 0;
}
