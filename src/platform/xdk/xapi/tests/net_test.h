/* net.c for a test, whole: include this instead of linking it and the test
 * reaches its statics. Its clock, its socket and this console's pad are the
 * test's (the nt_ functions, which the includer defines after this): time
 * moves only when the test moves it, a datagram goes to nt_sent and comes
 * from nt_arrived, and nothing leaves the process. net.c's own code is as it
 * ships; only the system calls and the few platform functions below are
 * replaced, by macros defined after every header net.c includes. */
#ifndef GDL_XAPI_NET_TEST_H
#define GDL_XAPI_NET_TEST_H

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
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
#endif

#include "gdl_net.h"
#include "gdl_platform.h"
#include "gdl_server.h"

#include "../net_chat.h"
#include "../net_log.h"
#include "../net_resume.h"
#include "../net_sim.h"
#include "../net_wire.h"
#include "../savestore.h"
#include "../xapi_internal.h"

#include <SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The test's. The clock in microseconds, never 0 and never going back (net.c
 * keeps the times of a few notices in function statics). */
static uint64_t nt_now(void);
/* net.c waits up to this long for a packet, or sleeps: let the time pass, or
 * leave. */
static void nt_wait(uint64_t us);
static void nt_sleep(uint64_t us);
static void nt_sent(const struct sockaddr_in *to, const void *data, size_t n);
/* The next datagram that has come by now: its length, or -1 for none. */
static int nt_arrived(void *buf, size_t cap, struct sockaddr_in *from);
static int nt_any_arrived(void);
static uint32_t nt_frame(void);
static void nt_pad(GdlNetPad *p);

/* The socket's number: never handed to the system. */
#define NT_SOCK 7

static int nt_select(const struct timeval *tv)
{
    if (!nt_any_arrived())
        nt_wait((uint64_t)tv->tv_sec * 1000000u + (uint64_t)tv->tv_usec);
    return nt_any_arrived();
}

#ifdef _WIN32
#define closesocket(s) ((void)(s), 0)
#else
static int nt_close(int fd)
{
    return fd == NT_SOCK ? 0 : close(fd);
}
#define close(fd) nt_close(fd)
#endif
#define sendto(s, data, n, flags, to, tolen) \
    nt_sent((const struct sockaddr_in *)(const void *)(to), (data), (size_t)(n))
#define recvfrom(s, buf, cap, flags, from, fromlen) \
    ((void)(fromlen), nt_arrived((buf), (size_t)(cap), (struct sockaddr_in *)(void *)(from)))
#define select(n, r, w, e, tv) nt_select(tv)
#define SDL_GetPerformanceCounter() nt_now()
#define SDL_GetPerformanceFrequency() ((uint64_t)1000000u)
#define SDL_Delay(ms) nt_sleep((uint64_t)(ms) * 1000u)
/* The goodbye at the process's exit: the test's consoles are gone by then. */
#define atexit(f) ((void)(f))
#define gdl_clock_frame() nt_frame()
#define gdl_clock_set_frame_us(us) ((void)(us))
#define gdl_pad_local_state(p) nt_pad(p)
#define gdl_pad_keys(n) ((void)(n), (const uint8_t *)NULL)
#define gdl_platform_poll() 1
#define gdl_timer_mid_frame_now() ((void)0)

#include "../net.c"

/* Console i's address on the test's LAN, 192.0.2.<i + 1>:<5000 + i>. */
#define NT_LAN 0xC0000201u
static void nt_addr(struct sockaddr_in *a, int i)
{
    memset(a, 0, sizeof(*a));
    a->sin_family = AF_INET;
    a->sin_addr.s_addr = htonl(NT_LAN + (uint32_t)i);
    a->sin_port = htons((uint16_t)(5000 + i));
}

/* Every static a session leaves behind, as a new process has it. */
static void nt_reset(void)
{
    memset(peers, 0, sizeof(peers));
    memset(own, 0, sizeof(own));
    memset(mine, 0, sizeof(mine));
    memset(mates, 0, sizeof(mates));
    memset(merged, 0, sizeof(merged));
    memset(hashes, 0, sizeof(hashes));
    memset(links, 0, sizeof(links));
    memset(&lobby, 0, sizeof(lobby));
    memset(&room_set, 0, sizeof(room_set));
    room_in_game = room_echo = room_server_sent = 0;
    room_server_us = 0;
    promote_want = promote_tries = 0;
    promote_us = 0;
    memset(&mig, 0, sizeof(mig));
    mig.cand = -1;
    memset(&hand, 0, sizeof(hand));
    hand.to = hand.cand = -1;
    hand.hold_s = 30;
    memset(&cp, 0, sizeof(cp));
    memset(&cu, 0, sizeof(cu));
    memset(&repick, 0, sizeof(repick));
    memset(&late, 0, sizeof(late));
    memset(&ss, 0, sizeof(ss));
    ss.said_end = 1; /* no line in netplay-stats.txt */
    for (int i = 0; i < PORTS; i++) {
        mates[i].rtt_ms = -1;
        for (int k = 0; k < PORTS; k++)
            peers[i].mesh_ms[k] = -1;
    }
    sock = NT_SOCK;
    online = 0;
    active = 0;
    mode = 0;
    host_port = 0;
    term = 0;
    key = 0;
    my_peer = NETW_NO_PEER;
    delay = DELAY_MIN;
    delay_auto = 1;
    rollback_cover = ROLLBACK_COVER;
    timeout_us = 20000000u;
    pace = 1;
    sync_on = 0;
    sync_us = 0;
    mesh_on = 1;
    raise_max = raise_to = 0;
    raise_frame = 0;
    raise_setting = -1;
    rw_start = rw_waits = 0;
    rw_wait_us = 0;
    gdl_net_rollback_window = 0;
    gdl_net_run_ahead = 0;
    gdl_net_replaying = 0;
    gdl_net_hash = NULL;
    gdl_net_hash_at = NULL;
    rollback_want = 4;
    desync_frame = UINT32_MAX;
    desync_told = 0;
    checks_ok = 0;
    resync_on = 1;
    copy_on = 0; /* the live copy has its own tests */
    gdl_net_resync_want = 0;
    gdl_net_resync_from = 0;
    rs_seen = rs_done = 0;
    rs_done_after = 0;
    resyncs_ok = 0;
    host_rs_tried = host_rs_failed = 0;
    host_hash_last = 0;
    pend_hash_frame = 0;
    pend_hash = 0;
    host_lead = 0;
    host_lost = 0;
    host_bye = 0;
    host_gone_stop = 0;
    last_send_us = 0;
    leave_held_us = 0;
    leave_at = 0;
    movie_seq = 0;
    movie_in = movie_done_here = 0;
    start_mask = 0;
    final_through = own_through = input_through = host_acked = 0;
}

#endif
