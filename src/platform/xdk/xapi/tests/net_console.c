/* One console of test_net_frames.c (net_consoles.h): net.c whole, with its
 * own statics. Compiled once for each console, NET_CONSOLE 0 to 3
 * (CMakeLists.txt). net.c's global names get the console's number, or the
 * link would find each defined four times: net_console_names.h, which the
 * build makes from net.c (net_console_names.cmake). */
#define NC_CAT(name, n) name##_c##n
#define NC_NAME(name, n) NC_CAT(name, n)
#define NC(name) NC_NAME(name, NET_CONSOLE)

#include "net_console_names.h"

#include "net_test.h"

#include "net_consoles.h"

#include <setjmp.h>

#define SESSION_KEY 0x1122334455667788ull

/* net.c holds a frame inside gdl_net_frame, in its own loop, and here every
 * console runs in one thread: so where the loop would sleep, the console
 * leaves it (longjmp) and the test calls the frame again later. rollback.c
 * leaves a frame the same way and runs it again; net.c then keeps the pad it
 * read (host_frame, join_frame). */
static jmp_buf con_out;
static int con_inside;       /* 1 in gdl_net_frame, 2 in gdl_net_wait_final */
static uint32_t con_frame_n;
static int con_waits;
static uint64_t con_deadline; /* deadline_us as the frame found it */
static char con_end[80], con_next[80];

static uint64_t nt_now(void)
{
    return world_us;
}

static uint32_t nt_frame(void)
{
    return con_frame_n;
}

static void nt_pad(GdlNetPad *p)
{
    world_pad(NET_CONSOLE, con_frame_n, p);
}

static void nt_wait(uint64_t us)
{
    (void)us;
    if (con_inside)
        longjmp(con_out, NET_WAITS);
}

/* The barrier's wait sleeps between its looks at the socket. In a frame only
 * a console on its way out does (between a goodbye's copies): those few ms
 * pass for everyone. */
static void nt_sleep(uint64_t us)
{
    if (con_inside == 2)
        longjmp(con_out, NET_WAITS);
    world_us += us;
}

static int nt_any_arrived(void)
{
    return world_ready(NET_CONSOLE);
}

/* A console that moved (world_moves) sends from another port, and what goes
 * to the one it had is lost. */
static uint16_t port_of(int i)
{
    return htons((uint16_t)(5000 + i + 100 * world_moves[i]));
}

static void nt_sent(const struct sockaddr_in *to, const void *data, size_t n)
{
    int i = (int)(ntohl(to->sin_addr.s_addr) - NT_LAN);

    if (to->sin_port == htons(SERVER_PORT))
        world_send(NET_CONSOLE, WORLD_SERVER, data, n);
    else if (i >= 0 && i < CONSOLES && to->sin_port == port_of(i))
        world_send(NET_CONSOLE, i, data, n);
}

static int nt_arrived(void *buf, size_t cap, struct sockaddr_in *from)
{
    int who = -1, n = world_recv(NET_CONSOLE, buf, cap, &who);

    if (n > 0) {
        if (who == WORLD_SERVER)
            *from = server_addr;
        else {
            nt_addr(from, who);
            from->sin_port = port_of(who);
        }
    }
    return n;
}

static void on_end(const char *title, const char *line)
{
    (void)line;
    snprintf(con_end, sizeof(con_end), "%s", title);
}

static void on_title(int code, const char *next)
{
    (void)code;
    snprintf(con_next, sizeof(con_next), "%s", next ? next : "");
    longjmp(con_out, NET_OVER);
}

static uint64_t hash_now(void)
{
    return world_hash(NET_CONSOLE, con_frame_n);
}

static uint64_t hash_then(uint32_t f)
{
    return world_hash(NET_CONSOLE, f);
}

/* The session as the lobby starts it (host_lobby and join_lobby, from
 * choose_delay and T_START on), without the lobby. */
static void con_open(const NetOpen *o)
{
    nt_reset();
    con_inside = con_waits = 0;
    con_end[0] = con_next[0] = 0;
    mode = NET_CONSOLE == 0 ? 1 : 2;
    lobby.mode = mode;
    key = SESSION_KEY;
    my_peer = NET_CONSOLE;
    local_port = NET_CONSOLE;
    start_mask = (uint8_t)o->players;
    lobby.in_mask = o->players;
    delay = o->delay;
    gdl_net_rollback_window = o->window;
    timeout_us = (uint64_t)o->timeout_s * 1000000u;
    raise_max = mode == 1 ? o->raise_max : 0;
    room_set.best_host = o->best_host != 0;
    if (o->best_host > 1)
        hand.hold_s = (unsigned)o->best_host;
    online = o->relayed;
    if (online) {
        memset(&server_addr, 0, sizeof(server_addr));
        server_addr.sin_family = AF_INET;
        server_addr.sin_addr.s_addr = htonl(NT_LAN + 98);
        server_addr.sin_port = htons(SERVER_PORT);
        room_state = 1;
        room_handle = 0x0102;
        room_key = SESSION_KEY;
        room_peer = NET_CONSOLE;
        host_place = 0;
        room_in_game = room_echo = mode == 1; /* a joiner has said no settings */
        relay_only = 1;
    }
    for (int i = 0; i < PORTS; i++) {
        struct sockaddr_in a;
        if (i == NET_CONSOLE || !((o->players >> i) & 1))
            continue;
        if (online)
            stand_in(&a, (unsigned)i);
        else
            nt_addr(&a, i);
        links[i].known = online;
        links[i].path = GDL_NET_PATH_RELAYED;
        if (i == 0)
            host_addr = a;
        else if (mode == 2 && o->mesh) {
            mates[i].known = !online;
            mates[i].addr = a;
        }
        if (mode == 1) {
            peers[i].used = 1;
            peers[i].addr = a;
            peers[i].rollback = 1;
            peers[i].rollback_window = o->window;
        }
    }
    mesh_on = o->mesh;
    gdl_net_hash = o->hashes ? hash_now : NULL;
    gdl_net_hash_at = o->hashes ? hash_then : NULL;
    gdl_net_end_hook = on_end;
    gdl_net_title_hook = on_title;
    gdl_net_notice_hook = NULL;
    begin_session();
}

static int con_run(int what, uint32_t f)
{
    int r = NET_RAN;

    con_inside = what;
    switch (setjmp(con_out)) {
    case 0:
        if (what == 1)
            gdl_net_frame();
        else
            gdl_net_wait_final(f);
        break;
    case NET_WAITS:
        r = NET_WAITS;
        break;
    default:
        r = NET_OVER;
        break;
    }
    con_inside = 0;
    return r;
}

static int con_frame(uint32_t n)
{
    int r;

    /* The same frame's hold again: its time counts from where it did. */
    if (con_waits && n == con_frame_n)
        deadline_us = con_deadline;
    else
        con_deadline = deadline_us;
    con_frame_n = n;
    r = con_run(1, 0);
    con_waits = r == NET_WAITS;
    return r;
}

static int con_wait_final(uint32_t f)
{
    return con_run(2, f);
}

static void con_ahead(int frames)
{
    gdl_net_run_ahead = frames;
}

static void con_waited(uint32_t n, uint64_t us)
{
    raise_check(n, us);
}

static void con_look(NetLook *l)
{
    memset(l, 0, sizeof(*l));
    l->host = mode == 1;
    l->host_port = host_port;
    l->term = term;
    l->delay = delay;
    l->raise_to = raise_to;
    l->raise_frame = raise_frame;
    l->desync_frame = desync_frame;
    l->checks = checks_ok;
    l->resyncs = resyncs_ok;
    for (int k = 0; k < PORTS; k++)
        l->mesh_ms[k] = mates[k].rtt_ms;
    memcpy(l->end, con_end, sizeof(l->end));
    memcpy(l->next, con_next, sizeof(l->next));
}

static int con_resync_wanted(uint32_t *from)
{
    *from = gdl_net_resync_from;
    return gdl_net_resync_want;
}

const NetConsole NC(net_console) = {
    con_open,
    con_frame,
    con_wait_final,
    con_ahead,
    con_waited,
    con_look,
    gdl_net_final_through,
    gdl_net_final_pad,
    gdl_net_own_pad,
    gdl_net_port_connected,
    gdl_net_port_state,
    gdl_net_movie_begin,
    gdl_net_movie_done,
    gdl_net_movie_all_done,
    gdl_net_movie_end,
    con_resync_wanted,
    gdl_net_resync_result,
};
