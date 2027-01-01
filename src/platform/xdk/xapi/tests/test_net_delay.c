/* net_delay: what a network game's host decides from the links (net.c): the
 * delay between a press and its move, from the lobby's pings, and when it
 * goes up mid-game; each link's loss; whose game came apart, from the state
 * hashes; when another player should be the host; whom a held frame says it
 * waits for as a player drops out; and the small readers
 * beside them (addresses, room settings, the public list, why a console
 * wasn't let in). net.c is included whole (net_test.h), on the test's clock,
 * and one console's state is set up by hand: test_net_frames.c plays whole
 * consoles against each other. */
#include "net_test.h"

#include "check.h"

/* The test's clock, and what net.c sent. */
static uint64_t clock_us = 1000000u;
static uint32_t frame_now;
static struct {
    struct sockaddr_in to;
    unsigned char b[NETW_MAX];
    size_t n;
} out_last;
static unsigned out_n;
static unsigned heard_from; /* the joiners heard all the time, a mask */

static uint64_t nt_now(void)
{
    return clock_us;
}

static void nt_sleep(uint64_t us)
{
    clock_us += us;
    for (int i = 0; i < PORTS; i++)
        if (heard_from & (1u << i))
            peers[i].heard_us = clock_us;
}

static void nt_wait(uint64_t us)
{
    nt_sleep(us);
}

static void nt_sent(const struct sockaddr_in *to, const void *data, size_t n)
{
    CHECK(n <= NETW_MAX);
    out_last.to = *to;
    memcpy(out_last.b, data, n);
    out_last.n = n;
    out_n++;
}

static int nt_arrived(void *buf, size_t cap, struct sockaddr_in *from)
{
    (void)buf;
    (void)cap;
    (void)from;
    return -1;
}

static int nt_any_arrived(void)
{
    return 0;
}

static uint32_t nt_frame(void)
{
    return frame_now;
}

static void nt_pad(GdlNetPad *p)
{
    memset(p, 0, sizeof(*p));
}

/* This console hosts `joiners` others, rollback on for all. */
static void host(int joiners)
{
    nt_reset();
    mode = 1;
    key = 77;
    my_peer = 0;
    local_port = 0;
    active = 1;
    for (int i = 1; i <= joiners; i++) {
        peers[i].used = 1;
        nt_addr(&peers[i].addr, i);
        peers[i].rollback = 1;
        peers[i].rollback_window = 4;
        peers[i].in_us = peers[i].heard_us = clock_us;
    }
}

/* n of its pings took this long; clean: read at once on both sides. */
static void pings(int i, unsigned n, uint32_t us, int clean)
{
    Peer *p = &peers[i];
    while (n--) {
        p->rtt[p->rtt_at] = us;
        p->rtt_clean[p->rtt_at] = (uint8_t)clean;
        p->rtt_at = (p->rtt_at + 1) % PINGS;
        if (p->rtt_n < PINGS)
            p->rtt_n++;
    }
}

/* The delay from the pings ------------------------------------------------------- */

/* A joiner's round trip is the 90th percentile of its last 20. */
static void round_trips(void)
{
    host(1);
    CHECK(peer_p90(&peers[1]) == UINT32_MAX);
    pings(1, 1, 31000, 1);
    CHECK_EQ(peer_p90(&peers[1]), 31000);
    /* A Wi-Fi spike or two among 20 say nothing; a tenth and more do. */
    host(1);
    pings(1, 18, 30000, 1);
    pings(1, 2, 900000, 1);
    CHECK_EQ(peer_p90(&peers[1]), 30000);
    pings(1, 1, 900000, 1); /* the oldest goes */
    CHECK_EQ(peer_p90(&peers[1]), 900000);
    /* A Switch drawing its lobby read its pings late, 33 to 38 ms on a link
     * of 7, and the delay came out a frame high: with 10 exact ones the
     * others don't count. */
    host(1);
    pings(1, 10, 36000, 0);
    pings(1, 10, 7000, 1);
    CHECK_EQ(peer_p90(&peers[1]), 7000);
    host(1);
    pings(1, 11, 36000, 0);
    pings(1, 9, 7000, 1);
    CHECK_EQ(peer_p90(&peers[1]), 36000);
}

/* docs/netplay.md, "The delay", and docs/rollback.md, "Input delay". */
static void delay_table(void)
{
    static const struct {
        unsigned ms, lockstep, rollback;
    } t[] = {{0, 2, 2},   {7, 2, 2},   {24, 2, 2},  {25, 3, 2},  {50, 3, 2},  {58, 3, 2},
             {59, 4, 2},  {92, 4, 2},  {93, 5, 3},  {100, 5, 3}, {126, 5, 3}, {127, 6, 4},
             {160, 6, 4}, {200, 8, 4}, {400, 8, 4}, {5000, 8, 4}};

    nt_reset();
    for (size_t k = 0; k < sizeof(t) / sizeof(t[0]); k++) {
        CHECK_EQ(delay_pick(t[k].ms * 1000u, 0), t[k].lockstep);
        CHECK_EQ(delay_pick(t[k].ms * 1000u, 4), t[k].rollback);
    }
    for (int w = 0; w <= 8; w++) {
        unsigned was = 0;
        for (uint32_t us = 0; us <= 400000; us += 250) {
            unsigned d = delay_pick(us, w), all = delay_for(us);
            /* 2 to 8 frames; a slower link never gets fewer. */
            CHECK(d >= 2 && d <= 8 && d >= was && d <= all);
            /* The delay and the window together cover the round trip, or
             * every frame would wait for its pads. */
            CHECK(d + (unsigned)w >= all);
            was = d;
        }
    }
    CHECK_EQ(delay_pick(UINT32_MAX - 1, 0), 8);
}

/* The lobby's: the worst joiner's round trip, and every console's smallest
 * window (a console with 2 beside ones with 4). */
static void delay_of_a_lobby(void)
{
    host(3);
    CHECK_EQ(delay_now(), 0); /* nothing known yet */
    CHECK_EQ(lobby_window(), 4);
    pings(1, 20, 20000, 1);
    CHECK_EQ(delay_now(), 2);
    pings(3, 20, 240000, 1);
    CHECK_EQ(delay_now(), 4);
    peers[2].rollback_window = 2;
    CHECK_EQ(lobby_window(), 2);
    CHECK_EQ(delay_now(), 6);
    peers[2].rollback = 0; /* one without it: everyone waits for the pads */
    CHECK_EQ(lobby_window(), 0);
    CHECK_EQ(delay_now(), 8);
    peers[2].used = 0;
    CHECK_EQ(lobby_window(), 4);
    CHECK_EQ(delay_now(), 4);
    rollback_want = 0;
    CHECK_EQ(lobby_window(), 0);
    /* [net] delay = 3: 3, whatever the pings. */
    delay_auto = 0;
    delay = 3;
    CHECK_EQ(delay_now(), 3);
}

static void delay_at_the_start(void)
{
    /* A joiner whose pings never came back counts as 200 ms. */
    host(2);
    pings(1, 20, 10000, 1);
    choose_delay();
    CHECK_EQ(delay, 8);
    CHECK_EQ(ss.rtt_us, 0); /* not measured: the stats don't say 200 */
    host(2);
    gdl_net_rollback_window = 4;
    pings(1, 20, 10000, 1);
    choose_delay();
    CHECK_EQ(delay, 4);
    CHECK_EQ(raise_max, 8);
    CHECK_EQ(lobby.delay, 4);

    /* The slowest joiner's, whichever port it has. */
    host(3);
    gdl_net_rollback_window = 4;
    pings(1, 20, 12000, 1);
    pings(2, 20, 110000, 1);
    pings(3, 20, 40000, 1);
    choose_delay();
    CHECK_EQ(delay, 3);
    CHECK_EQ(ss.rtt_us, 110000);

    /* A set delay stays, and stays mid-game too. */
    host(1);
    delay_auto = 0;
    delay = 3;
    gdl_net_rollback_window = 4;
    pings(1, 20, 300000, 1);
    choose_delay();
    CHECK_EQ(delay, 3);
    CHECK_EQ(raise_max, 0);

    /* Lockstep: up to two frames more, at least to 4, at most to 8. */
    host(1);
    pings(1, 20, 10000, 1);
    choose_delay();
    CHECK_EQ(delay, 2);
    CHECK_EQ(raise_max, 4);
    host(1);
    pings(1, 20, 150000, 1);
    choose_delay();
    CHECK_EQ(delay, 6);
    CHECK_EQ(raise_max, 8);
    host(1);
    pings(1, 20, 200000, 1);
    choose_delay();
    CHECK_EQ(raise_max, 8);
    /* GDL_NET_RAISE: never, or up to a number. */
    host(1);
    raise_setting = 0;
    gdl_net_rollback_window = 4;
    pings(1, 20, 10000, 1);
    choose_delay();
    CHECK_EQ(raise_max, 0);
    raise_setting = 5;
    choose_delay();
    CHECK_EQ(raise_max, 5);
    raise_setting = 30;
    choose_delay();
    CHECK_EQ(raise_max, 8);
}

/* The start waits for every joiner's 20 pings, 6 s at most each. */
static void start_waits_for_pings(void)
{
    host(2);
    pings(1, 20, 10000, 1);
    pings(2, 19, 10000, 1);
    CHECK(!pings_ready());
    delay_auto = 0;
    CHECK(pings_ready());
    delay_auto = 1;
    pings(2, 1, 10000, 1);
    CHECK(pings_ready());
    host(2);
    pings(1, 20, 10000, 1);
    clock_us += PING_WAIT_US;
    CHECK(!pings_ready());
    clock_us += 1;
    CHECK(pings_ready()); /* player 3 never answered: 200 ms then */
    /* Online, a path still being tried isn't the one the game will use. */
    host(1);
    online = 1;
    pings(1, 20, 10000, 1);
    links[1].path = GDL_NET_PATH_TRYING;
    CHECK(!pings_ready());
    links[1].path = GDL_NET_PATH_RELAYED;
    CHECK(pings_ready());
}

/* Player i's answer to the last ping sent, `us` later; held: how long that
 * console had left it lying. */
static void pong(int i, uint64_t us, uint32_t held)
{
    Buf in, o;
    NetHeader h;
    uint32_t seq;
    uint64_t t;

    CHECK_EQ(netw_parse(&in, out_last.b, out_last.n, &h), 1);
    CHECK_EQ(h.type, T_PING);
    seq = g32(&in);
    t = g64(&in);
    CHECK(!in.bad && t == clock_us);
    clock_us += us;
    netw_header(&o, T_PONG, (unsigned)i, key);
    p32(&o, seq);
    p64(&o, t);
    p32(&o, held);
    CHECK_EQ(netw_parse(&in, o.b, o.n, &h), 1);
    host_pong(&peers[i], &in);
}

/* The lobby's pings themselves: ten a second to each joiner; the round trip
 * from the answer, and the share that never came. */
static void lobby_pings(void)
{
    unsigned was;

    host(1);
    CHECK_EQ(peer_loss(&peers[1]), -1);
    was = out_n;
    for (int k = 0; k < 60; k++) {
        unsigned n = out_n;
        host_ping();
        CHECK_EQ(out_n, n + 1);
        host_ping(); /* not twice in the 100 ms */
        CHECK_EQ(out_n, n + 1);
        if (k % 10 == 3) { /* one in ten lost */
            clock_us += 100000;
            continue;
        }
        pong(1, 20000, 0);
        clock_us += 80000;
    }
    CHECK_EQ(out_n - was, 60);
    CHECK_EQ(peers[1].rtt_n, PINGS);
    CHECK_EQ(peer_p90(&peers[1]), 20000);
    CHECK_EQ(peer_loss(&peers[1]), 10);
    host_ping();
    CHECK_EQ(lobby.ping[1], 20);
    CHECK_EQ(lobby.loss[1], 10);
    CHECK_EQ(lobby.delay, 2);
    CHECK_EQ(gdl_net_bars(lobby.ping[1], lobby.loss[1]), 3); /* 20 ms, but losing */
    /* The newest second's may still be on their way; after six they are
     * the past. */
    clock_us += 400000;
    CHECK_EQ(peer_loss(&peers[1]), 10);
    clock_us += 5000000;
    CHECK_EQ(peer_loss(&peers[1]), -1);
    /* An answer that was left lying a while counts half of that. */
    host_ping();
    pong(1, 40000, 30000);
    CHECK_EQ(peers[1].rtt[(peers[1].rtt_at + PINGS - 1) % PINGS], 25000);
    CHECK_EQ(peers[1].rtt_clean[(peers[1].rtt_at + PINGS - 1) % PINGS], 0);
    /* One from five seconds ago (a stalled console) doesn't count at all. */
    clock_us += 100000;
    host_ping();
    was = peers[1].rtt_at;
    pong(1, 5000001, 0);
    CHECK_EQ(peers[1].rtt_at, was);
}

/* Raising the delay ------------------------------------------------------------ */

/* A session under way on this host at frame n: delay 3, may go to 8. */
static void playing(uint32_t n, int window)
{
    host(2);
    gdl_net_rollback_window = window;
    /* A load at the session's start only (raise_check keeps the last
     * lockstep frame in a function static). */
    gdl_net_run_ahead = 0;
    raise_check(0, 0);
    gdl_net_run_ahead = window;
    delay = 3;
    raise_max = 8;
    final_through = n;
}

/* Frames from..to, those in every `every`th waiting `us`. */
static void waits(uint32_t from, uint32_t to, unsigned every, uint32_t us)
{
    for (uint32_t n = from; n <= to; n++)
        raise_check(n, (n - from) % every == every - 1 ? us : 0);
}

/* docs/netplay.md, "Raising the delay": two waits or more, 100 ms or more
 * in all, within 300 frames. */
static void raise_wanted(void)
{
    playing(1000, 4);
    waits(1000, 1009, 5, 50000); /* 1004 and 1009 */
    CHECK_EQ(raise_to, 4);
    /* Past every frame a console may have run on predicted pads: nobody can
     * be told of it too late. */
    CHECK_EQ(raise_frame, 1000 + 4 + 2);
    CHECK_EQ(delay, 3); /* not before that frame */
    waits(1010, 1100, 5, 50000);
    CHECK_EQ(raise_to, 4); /* one at a time */

    /* Lockstep: from the frame after the last one merged. */
    playing(1000, 0);
    waits(1000, 1009, 5, 50000);
    CHECK_EQ(raise_to, 4);
    CHECK_EQ(raise_frame, 1000 + 2);

    /* Under 100 ms in all, or a wait alone: nothing. */
    playing(1000, 4);
    waits(1000, 1009, 5, 49999);
    CHECK_EQ(raise_to, 0);
    playing(1000, 0);
    raise_check(1000, 5000000);
    CHECK_EQ(raise_to, 0);
    /* Waits of a millisecond are none, however many. */
    playing(1000, 4);
    waits(1000, 1299, 1, 1000);
    CHECK_EQ(raise_to, 0);
    /* Ten seconds apart they don't add up. */
    playing(1000, 4);
    raise_check(1000, 0);
    raise_check(1100, 60000);
    raise_check(1300, 60000);
    raise_check(1500, 30000);
    CHECK_EQ(raise_to, 0);
    raise_check(1599, 60000);
    CHECK_EQ(raise_to, 4);

    /* The first ten seconds (everyone's loads) don't count. */
    playing(0, 4);
    waits(1, 299, 5, 50000);
    CHECK_EQ(raise_to, 0);

    /* A set delay, or at its most. */
    playing(1000, 4);
    raise_max = 0;
    waits(1000, 1100, 5, 50000);
    CHECK_EQ(raise_to, 0);
    raise_max = 3;
    waits(1101, 1200, 5, 50000);
    CHECK_EQ(raise_to, 0);
}

/* With rollback only play that keeps waiting a little past the window says
 * the delay is short: a menu or a load waits by design, the frames after a
 * load for the slower console, and one long hitch is no matter of delay. */
static void raise_not_for_loads(void)
{
    playing(1000, 4);
    gdl_net_run_ahead = 0;
    waits(1000, 1050, 5, 50000);
    gdl_net_run_ahead = 4;
    waits(1051, 1050 + 89, 5, 50000);
    CHECK_EQ(raise_to, 0);
    waits(1050 + 90, 1050 + 99, 5, 50000);
    CHECK_EQ(raise_to, 4);

    playing(1000, 4);
    waits(1000, 1100, 5, 2 * FRAME_US + 1);
    CHECK_EQ(raise_to, 0);
    waits(1101, 1110, 5, 2 * FRAME_US);
    CHECK_EQ(raise_to, 4);
}

/* After a raise the waits that brought it (a stall goes on a while) don't
 * count: the new delay gets 300 frames first. */
static void raise_again(void)
{
    playing(1000, 4);
    waits(1000, 1009, 5, 50000);
    CHECK_EQ(raise_frame, 1006);
    raise_apply(1006, own);
    CHECK_EQ(delay, 4);
    CHECK_EQ(ss.raises, 1);
    final_through = 1300;
    waits(1007, 1305, 5, 50000);
    CHECK_EQ(raise_to, 4);
    waits(1306, 1315, 5, 50000);
    CHECK_EQ(raise_to, 5);
    CHECK_EQ(raise_frame, 1306);
}

/* At its frame, this console's last pad fills every frame in between, for a
 * raise of several frames too (a far player joined mid-game): nothing waits
 * for those frames, and no press is lost or given twice. */
static void raise_fills(void)
{
    playing(500, 4);
    delay = 2;
    for (uint32_t f = 0; f < RING; f++)
        own[f].lx = (int16_t)(f + 1);
    own_through = 501; /* read at 499 */
    raise_frame = 500;
    raise_to = 5;
    raise_apply(499, own); /* not yet */
    CHECK_EQ(delay, 2);
    raise_apply(500, own);
    CHECK_EQ(delay, 5);
    for (uint32_t f = 502; f < 505; f++)
        CHECK_EQ(own[f & (RING - 1)].lx, own[501 & (RING - 1)].lx);
    CHECK_EQ(own[501 & (RING - 1)].lx, (501 & (RING - 1)) + 1);
    CHECK_EQ(own[505 & (RING - 1)].lx, (505 & (RING - 1)) + 1); /* the next to read */
    raise_apply(501, own); /* once */
    CHECK_EQ(delay, 5);
    CHECK_EQ(ss.raises, 1);
}

/* A player who joined mid-game is pinged like in the lobby, and the delay is
 * picked again for the slowest link: up at once, as one raise, or left. */
static void delay_for_a_late_player(void)
{
    host(2);
    delay = 2;
    final_through = 5000;
    gdl_net_rollback_window = 4;
    pings(1, 20, 15000, 1);
    repick.seat = 2;
    repick.since_us = clock_us;
    for (int k = 0; k < 20; k++) {
        repick_check(5000);
        CHECK_EQ(repick.seat, 2); /* still measuring */
        pong(2, 150000, 0);
    }
    CHECK_EQ(raise_to, 0);
    repick_check(5000);
    CHECK_EQ(repick.seat, 0);
    CHECK_EQ(raise_to, 4);
    CHECK_EQ(raise_frame, 5000 + 4 + 2);

    /* Never down: a near player joining a far one's game. */
    host(2);
    delay = 4;
    gdl_net_rollback_window = 4;
    pings(1, 20, 15000, 1);
    pings(2, 20, 15000, 1);
    repick.seat = 2;
    repick_check(5000);
    CHECK_EQ(repick.seat, 0);
    CHECK_EQ(raise_to, 0);

    /* Its pings never came back: 200 ms, after the lobby's 6 s. */
    host(2);
    delay = 2;
    gdl_net_rollback_window = 4;
    pings(1, 20, 15000, 1);
    repick.seat = 2;
    repick.since_us = clock_us;
    clock_us += PING_WAIT_US;
    repick_check(5000);
    CHECK_EQ(raise_to, 4);

    /* While another raise is on its way it waits for that one. */
    host(2);
    delay = 2;
    raise_to = 3;
    raise_frame = 5010;
    gdl_net_rollback_window = 4;
    pings(1, 20, 15000, 1);
    pings(2, 20, 150000, 1);
    repick.seat = 2;
    repick_check(5000);
    CHECK_EQ(repick.seat, 2);
    CHECK(raise_to == 3 && raise_frame == 5010);
    delay = 3;
    repick_check(5011);
    CHECK_EQ(raise_to, 4);

    /* Not a delay the player set, nor with GDL_NET_RAISE=0. */
    for (int k = 0; k < 2; k++) {
        host(2);
        delay = 2;
        gdl_net_rollback_window = 4;
        pings(2, 20, 150000, 1);
        if (k)
            raise_setting = 0;
        else
            delay_auto = 0;
        repick.seat = 2;
        repick_check(5000);
        CHECK(repick.seat == 0 && raise_to == 0);
    }
}

/* What a frame's wait for pads is: the part of it past the frame's own time.
 * Pads that came during the hold cost nothing. */
static void waits_measured(void)
{
    playing(1000, 4);
    deadline_us = 500000;
    CHECK_EQ(frame_stats(1000, 466000, 480000, 500000, 0, 0), 0);
    CHECK_EQ(frame_stats(1001, 466000, 560000, 560000, 0, 0), 60000);
    CHECK_EQ(frame_stats(1002, 600000, 650000, 650000, 0, 0), 50000); /* it came late itself */
    CHECK(ss.waits == 2 && ss.waits_big == 2 && ss.wait_max_us == 60000);
}

/* The session's stats: the gap most frames stay under. */
static void gaps(void)
{
    nt_reset();
    CHECK_EQ(gap_pct(50), 63); /* none yet */
    ss.gaps[34] = 98;
    ss.gaps[50] = 1;
    ss.gaps[63] = 1;
    CHECK_EQ(gap_pct(50), 34);
    CHECK_EQ(gap_pct(98), 34);
    CHECK_EQ(gap_pct(99), 50);
    CHECK_EQ(gap_pct(100), 63);
}

/* Whose game came apart ------------------------------------------------------------ */

/* The host's own hash at a frame, and player i's as its pads brought it. */
static void hash_here(uint32_t f, uint64_t h)
{
    hashes[(f / HASH_EVERY) % HASHES].frame = f;
    hashes[(f / HASH_EVERY) % HASHES].hash = h;
    host_hash_last = f;
}

static void hash_there(int i, uint32_t f, uint64_t h)
{
    peers[i].hash_frame = f;
    peers[i].hash = h;
    peers[i].hash_done = 0;
    host_check_hashes();
}

static void hashes_compared(void)
{
    host(2);
    hash_here(300, 11);
    hash_here(330, 12);
    hash_there(1, 300, 11);
    CHECK(checks_ok == 1 && peers[1].last_match == 300);
    host_check_hashes(); /* counted once */
    CHECK_EQ(checks_ok, 1);
    /* None sent yet; one for a frame this console hasn't come to; one so
     * old that its own is gone (16 are kept, 16 s): nobody is accused. */
    hash_there(2, 0, 99);
    hash_there(2, 360, 99);
    CHECK(peers[2].rs_state == RS_NONE && desync_frame == UINT32_MAX);
    hash_here(360, 13);
    hash_here(360 + 16 * 30, 14);
    hash_there(2, 360, 99);
    CHECK(peers[2].rs_state == RS_NONE && desync_frame == UINT32_MAX && peers[2].last_match == 0);

    /* A difference: that player's console is asked to run its frames again
     * from the last frame it was right, and nobody else's. */
    host(2);
    hash_here(300, 11);
    hash_there(1, 300, 11);
    hash_there(2, 300, 11);
    hash_here(330, 12);
    hash_there(1, 330, 12);
    hash_there(2, 330, 77);
    CHECK(peers[2].rs_state == RS_ASKED && peers[2].rs_from == 300 && peers[2].rs_serial == 1);
    CHECK(peers[1].rs_state == RS_NONE && desync_frame == UINT32_MAX);
    /* Its hashes from before it did are of the game that was off. */
    hash_here(360, 13);
    hash_there(2, 360, 78);
    CHECK(peers[2].rs_state == RS_ASKED && desync_frame == UINT32_MAX);
    peers[2].rs_state = RS_DONE;
    peers[2].rs_after = 390;
    hash_here(390, 14);
    hash_there(2, 390, 79);
    CHECK(peers[2].rs_state == RS_DONE && desync_frame == UINT32_MAX);
    /* A match from before it either doesn't put it right. */
    hash_there(2, 390, 14);
    CHECK(peers[2].rs_state == RS_DONE);
    hash_here(420, 15);
    hash_there(2, 420, 15);
    CHECK(peers[2].rs_state == RS_NONE && resyncs_ok == 1);
    /* Again within 30 s: it would only go on. The frame that differs is the
     * desync's. */
    hash_here(450, 16);
    hash_there(2, 450, 80);
    CHECK_EQ(desync_frame, 450);
}

/* A player's game still differs after its resync. With the others' right it
 * is that game's fault; with every one off, the host's: it runs its own
 * frames again, once, from the earliest frame anyone matched. */
static void hashes_all_differ(void)
{
    host(2);
    peers[1].last_match = 600;
    peers[2].last_match = 570;
    peers[2].rs_state = RS_DONE;
    peers[2].rs_after = 630;
    hash_here(660, 5);
    hash_there(1, 660, 6);
    CHECK_EQ(peers[1].rs_state, RS_ASKED);
    peers[1].rs_state = RS_DONE;
    peers[1].rs_after = 660;
    hash_here(690, 7);
    hash_there(1, 690, 8);
    /* Player 3's last word was no difference. */
    CHECK(!gdl_net_resync_want && desync_frame == 690);

    host(2);
    hash_here(570, 1);
    hash_there(1, 570, 1);
    hash_there(2, 570, 1);
    hash_here(600, 2);
    hash_there(1, 600, 2); /* player 3's got lost */
    hash_here(630, 5);
    hash_there(1, 630, 6);
    hash_there(2, 630, 6);
    CHECK(peers[1].rs_state == RS_ASKED && peers[1].rs_from == 600);
    CHECK(peers[2].rs_state == RS_ASKED && peers[2].rs_from == 570);
    peers[1].rs_state = peers[2].rs_state = RS_DONE; /* both did */
    peers[1].rs_after = peers[2].rs_after = 660;
    hash_here(690, 7);
    hash_there(1, 690, 8);
    CHECK(gdl_net_resync_want && gdl_net_resync_from == 570 && desync_frame == UINT32_MAX);
    gdl_net_resync_result(1);
    CHECK(!gdl_net_resync_want);
    /* What they sent before that is of no account; a match after it is all
     * well again. */
    hash_there(2, 690, 8);
    CHECK_EQ(desync_frame, UINT32_MAX);
    hash_here(720, 9);
    hash_there(1, 720, 9);
    CHECK(peers[1].rs_state == RS_NONE && peers[2].rs_state == RS_DONE);
    /* Player 3's still differs: now it is a desync, and the host doesn't
     * try its own for ever. */
    hash_there(2, 720, 10);
    CHECK(!gdl_net_resync_want && desync_frame == 720);
}

/* A resync nobody hears of again, or one before any frame that matched. */
static void hashes_no_way_back(void)
{
    host(1);
    hash_here(60, 5);
    hash_there(1, 60, 6);
    CHECK_EQ(desync_frame, 60); /* no frame it was right */

    host(1);
    hash_here(300, 1);
    hash_there(1, 300, 1);
    hash_here(330, 2);
    hash_there(1, 330, 3);
    CHECK_EQ(peers[1].rs_deadline, 330 + 600);
    host_resync_tick(330 + 600 + 60);
    CHECK_EQ(desync_frame, UINT32_MAX);
    host_resync_tick(330 + 600 + 61);
    CHECK_EQ(desync_frame, 330); /* the first that may have differed */
    /* An earlier frame's word replaces it; a later one's doesn't. */
    tell_desync(360, 1, 0, 0);
    CHECK_EQ(desync_frame, 330);
    tell_desync(270, 1, 0, 0);
    CHECK_EQ(desync_frame, 270);
}

/* The host's place moved to player 2 (Best connection hosts): players 1 and
 * 3 are its joiners. */
static void host_moved(void)
{
    host(2);
    host_port = 1;
    local_port = 1;
    my_peer = 1;
    term = 1;
    peers[0] = peers[1];
    nt_addr(&peers[0].addr, 0);
    memset(&peers[1], 0, sizeof(peers[1]));
}

/* Player 1, the host until then, is a joiner like any other: its game counts
 * when it comes apart, when the others' do, and its link when somebody joins. */
static void player_one_counts_too(void)
{
    /* Its resync that nobody hears of again. */
    host_moved();
    hash_here(300, 1);
    hash_there(0, 300, 1);
    hash_here(330, 2);
    hash_there(0, 330, 3);
    CHECK_EQ(peers[0].rs_state, RS_ASKED);
    host_resync_tick(330 + 600 + 61);
    CHECK(peers[0].rs_state == RS_NONE && desync_frame == 330);

    /* Player 3's game is wrong and player 1's is right: not the host's. */
    host_moved();
    peers[0].last_match = peers[2].last_match = 600;
    peers[2].rs_state = RS_DONE;
    peers[2].rs_after = 660;
    hash_here(690, 4);
    hash_there(0, 690, 4);
    hash_there(2, 690, 5);
    CHECK(!gdl_net_resync_want && desync_frame == 690);

    /* Both differ: the host's, from the earliest frame either matched. */
    host_moved();
    peers[0].last_match = 570;
    peers[2].last_match = 600;
    peers[0].rs_state = peers[2].rs_state = RS_DONE;
    peers[0].rs_after = peers[2].rs_after = 660;
    peers[0].differs = 1;
    hash_here(690, 7);
    hash_there(2, 690, 8);
    CHECK(gdl_net_resync_want && gdl_net_resync_from == 570 && desync_frame == UINT32_MAX);
    CHECK(peers[0].rs_from == 570 && peers[2].rs_from == 570);
    gdl_net_resync_result(0); /* it can't */
    host_resync_tick(700);
    CHECK(peers[0].rs_state == RS_NONE && peers[2].rs_state == RS_NONE && desync_frame != UINT32_MAX);

    host_moved();
    delay = 2;
    gdl_net_rollback_window = 4;
    pings(0, 20, 150000, 1);
    pings(2, 20, 15000, 1);
    repick.seat = 2;
    repick_check(5000);
    CHECK_EQ(raise_to, 4);
}

/* Best connection hosts --------------------------------------------------------------- */

/* The round trips in ms: the host's to players 2 and 3, and theirs to each
 * other as both report it. */
static void links_ms(int to2, int to3, int between)
{
    pings(1, 20, (uint32_t)to2 * 1000u, 1);
    pings(2, 20, (uint32_t)to3 * 1000u, 1);
    for (int i = 1; i < 3; i++) {
        peers[i].mesh_heard = 1;
        peers[i].mesh_ms[3 - i] = between;
    }
}

static void best_session(void)
{
    host(2);
    room_set.best_host = 1;
    gdl_net_rollback_window = 4;
    gdl_net_run_ahead = 4;
}

/* Play from frame a to b, no menu or load. */
static void best_play(uint32_t a, uint32_t b)
{
    for (uint32_t n = a; n <= b; n++)
        best_tick(n);
}

static void best_links(void)
{
    best_session();
    CHECK(best_worst(0) == UINT32_MAX && best_worst(1) == UINT32_MAX); /* not measured */
    links_ms(20, 100, 30);
    CHECK_EQ(best_worst(0), 100000);
    CHECK_EQ(best_worst(1), 30000);
    CHECK_EQ(best_worst(2), 100000); /* its link to this host */
    peers[1].mesh_ms[2] = -2; /* those two have no path but the host */
    CHECK(best_worst(1) == UINT32_MAX);
    peers[2].dropped = 1; /* gone: its links count no more */
    CHECK_EQ(best_worst(0), 20000);
    CHECK_EQ(best_worst(1), 20000);
}

/* 20 ms better and held 30 s of game time: 882 frames of 34 ms. */
static void best_held(void)
{
    best_session();
    links_ms(30, 80, 61);
    best_play(3000, 3300);
    CHECK_EQ(hand.cand, -1); /* 19 ms */
    links_ms(30, 80, 60);
    best_play(3301, 3330);
    CHECK(hand.cand == 1 && hand.cand_since == 3330);
    best_play(3331, 5000);
    CHECK(!hand.on); /* held, but in play: it waits for a load */
    best_try(3330 + 881, 1);
    CHECK(!hand.on);
    final_through = 4210;
    best_try(3330 + 882, 1);
    CHECK(hand.on && hand.to == 1 && hand.ft == 4210);
    /* This host merges nothing past that frame: those are the new one's. */
    own_through = 4300;
    peers[1].have_through = peers[2].have_through = 4300;
    CHECK(!host_finalize());
    CHECK_EQ(final_through, 4210);

    /* Better for 20 s, not for a moment, better again: from the start. */
    best_session();
    links_ms(30, 80, 30);
    best_play(3000, 3600);
    CHECK_EQ(hand.cand_since, 3000);
    links_ms(30, 40, 30);
    best_play(3601, 3630);
    CHECK_EQ(hand.cand, -1);
    links_ms(30, 80, 30);
    best_play(3631, 4000);
    CHECK_EQ(hand.cand_since, 3660);

    /* Two about as good: which one is a hair better may change every
     * second, and the wait doesn't start again. */
    host(3);
    room_set.best_host = 1;
    gdl_net_rollback_window = gdl_net_run_ahead = 4;
    for (uint32_t n = 3000; n < 3600; n += 30) {
        int a = (n / 30) % 2;
        pings(1, 20, 21000u + (a ? 2000u : 0), 1);
        pings(2, 20, 21000u + (a ? 0 : 2000u), 1);
        pings(3, 20, 90000, 1);
        for (int i = 1; i < 4; i++) {
            peers[i].mesh_heard = 1;
            for (int k = 1; k < 4; k++)
                peers[i].mesh_ms[k] = 20;
        }
        best_play(n, n + 29);
    }
    CHECK_EQ(hand.cand_since, 3000);

    /* The room's setting off, or online a player with no direct path to
     * this host (its links end with it): nobody. */
    best_session();
    room_set.best_host = 0;
    links_ms(30, 80, 30);
    best_play(3000, 3100);
    CHECK_EQ(hand.cand, -1);
    best_session();
    online = 1;
    links[1].path = GDL_NET_PATH_RELAYED;
    links[2].path = GDL_NET_PATH_DIRECT;
    links_ms(30, 80, 30);
    best_play(3000, 3100);
    CHECK_EQ(hand.cand, -1);
    links[1].path = GDL_NET_PATH_DIRECT;
    best_play(3101, 3200);
    CHECK_EQ(hand.cand, 1);
}

/* Frames, one packet at a time ---------------------------------------------------------- */

/* Player 2's pads for frames first.. reach this host. */
static void pads_in(uint32_t first, unsigned count, uint32_t ack)
{
    struct sockaddr_in from;
    NetHeader h;
    Buf o, in;

    nt_addr(&from, 1);
    netw_header(&o, T_INPUT, 1, key);
    p32(&o, ack);
    p32(&o, 0);
    p64(&o, 0);
    p32(&o, first);
    p8(&o, count);
    for (unsigned k = 0; k < count; k++) {
        GdlNetPad pad;
        memset(&pad, 0, sizeof(pad));
        pad.lx = (int16_t)(first + k);
        ppad(&o, &pad);
    }
    CHECK_EQ(netw_parse(&in, o.b, o.n, &h), 1);
    host_packet(&in, &h, &from);
}

/* The host merges a frame only from the pads read for it: none past a hole
 * in what came, none twice, and not one frame before every player's is in.
 * What a player says it has only goes up. */
static void pads_make_frames(void)
{
    host(2);
    delay = 2;
    gdl_net_rollback_window = 4;
    final_through = own_through = 100;
    peers[1].have_through = peers[2].have_through = 100;
    for (int f = 0; f < RING; f++)
        peers[1].in[f].lx = -1; /* what lay in the ring before */
    own_through = 110;
    pads_in(102, 3, 50);
    CHECK_EQ(peers[1].have_through, 100);
    pads_in(99, 5, 40); /* 99 to 103: two it has already */
    CHECK_EQ(peers[1].have_through, 103);
    CHECK_EQ(peers[1].acked, 50);
    CHECK(!host_finalize()); /* player 3's aren't in */
    peers[2].have_through = 102;
    CHECK(host_finalize());
    CHECK_EQ(final_through, 102);
    CHECK(slot(101)->pad[1].lx == 101 && slot(102)->pad[1].lx == 102 && slot(102)->mask == 7);
    pads_in(104, 1, 101);
    CHECK_EQ(peers[1].acked, 101);
    pads_in(105, 1, 5000); /* it can't have what isn't merged */
    CHECK_EQ(peers[1].acked, 101);
    /* Player 3 out: from the next frame on, and nobody waits for it. */
    host_drop(2, "left");
    CHECK_EQ(peers[2].drop_frame, 103);
    CHECK(host_finalize());
    CHECK_EQ(final_through, 105); /* player 2's last */
    CHECK(slot(102)->mask == 7 && slot(103)->mask == 3 && slot(105)->mask == 3);
}

static void joiner(uint32_t through);

/* Every console asks each pass of a movie whether all are done with it: a
 * frame that isn't final says no, also in the session's first seconds, when
 * its place in the ring has never been used. */
static void movie_waits_for_final_frames(void)
{
    joiner(50);
    gdl_net_movie_begin();
    gdl_net_movie_done();
    frame_now = 51;
    CHECK(!gdl_net_movie_all_done());
    frame_now = 50; /* final, and nobody's pad says so yet */
    CHECK(!gdl_net_movie_all_done());
    for (int i = 0; i < 3; i++)
        slot(50)->pad[i].buttons = (uint16_t)(movie_tag() << GDL_NET_MOVIE_SHIFT);
    CHECK(gdl_net_movie_all_done());
    /* Another movie's tag is none: a console two movies behind. */
    slot(50)->pad[2].buttons = (uint16_t)((movie_tag() + 1) << GDL_NET_MOVIE_SHIFT);
    CHECK(!gdl_net_movie_all_done());
    slot(50)->mask = 3; /* that player is out: nobody waits for it */
    CHECK(gdl_net_movie_all_done());
    /* The session over mid-movie: this console alone. */
    active = 0;
    frame_now = 51;
    CHECK(gdl_net_movie_all_done());
    gdl_net_movie_end();
}

/* This console joined as player 2 of three, frames up to `through` final. */
static void joiner(uint32_t through)
{
    host(0);
    mode = 2;
    my_peer = 1;
    local_port = 1;
    delay = 2;
    start_mask = 7;
    gdl_net_rollback_window = gdl_net_run_ahead = 4;
    final_through = through;
    for (uint32_t f = through - 20; f <= through; f++) {
        slot(f)->frame = f;
        slot(f)->final = 1;
        slot(f)->mask = 7;
    }
    nt_addr(&host_addr, 0);
    mates[2].known = 1;
    nt_addr(&mates[2].addr, 2);
}

static Merged all_in(int16_t lx)
{
    Merged m;
    memset(&m, 0, sizeof(m));
    m.mask = 7;
    for (int i = 0; i < 3; i++)
        m.pad[i].lx = lx;
    return m;
}

/* The host's merged pads make frames final one after another: never one past
 * a hole, never one twice. A copy that differs is said (two hosts merged
 * it), and the first stands. */
static void merged_in_order(void)
{
    GdlNetPad st;
    Merged m = all_in(5);

    joiner(1000);
    take_merged(1002, &m);
    CHECK_EQ(gdl_net_final_through(), 1000);
    CHECK_EQ(gdl_net_final_pad(1002, 0, &st), -1);
    take_merged(1001, &m);
    CHECK_EQ(gdl_net_final_through(), 1001);
    CHECK(gdl_net_final_pad(1001, 2, &st) == 1 && st.lx == 5);
    lobby.note[0] = 0;
    take_merged(1001, &m);
    CHECK(lobby.note[0] == 0);
    m = all_in(6);
    take_merged(1001, &m);
    CHECK(strstr(lobby.note, "forked") != NULL);
    CHECK_EQ(gdl_net_final_through(), 1001);
    CHECK(gdl_net_final_pad(1001, 2, &st) == 1 && st.lx == 5);
    /* A port with no player in a final frame has no pad there, and a frame
     * long gone from the ring none to give. */
    m = all_in(7);
    m.mask = 3;
    take_merged(1002, &m);
    CHECK_EQ(gdl_net_final_pad(1002, 2, &st), 0);
    CHECK_EQ(gdl_net_final_pad(1002, 4, &st), -1);
    CHECK_EQ(gdl_net_final_pad(1002 - RING, 0, &st), -1);
}

/* Player 3's pads for frames first.. come straight to this console. */
static void peer_pads(uint32_t first, unsigned count, uint32_t ack)
{
    struct sockaddr_in from;
    NetHeader h;
    Buf o, in;

    nt_addr(&from, 2);
    netw_header(&o, T_PEERPADS, 2, key);
    p32(&o, ack);
    p16(&o, 0);
    p16(&o, 0);
    p16(&o, 0xFFFF);
    p32(&o, first);
    p8(&o, count);
    for (unsigned k = 0; k < count; k++) {
        GdlNetPad pad;
        memset(&pad, 0, sizeof(pad));
        pad.lx = (int16_t)(first + k);
        pad.buttons = 0xF001;
        ppad(&o, &pad);
    }
    CHECK_EQ(netw_parse(&in, o.b, o.n, &h), 1);
    join_packet(&in, &h, &from);
}

/* Another joiner's pads stand in for a prediction, for their frame or the
 * next ones, and not for one before them: the last final pad, which rollback
 * goes by then, is newer than any older one heard here. The host's word ends
 * it, also when it says the player is out. */
static void hints_from_a_joiner(void)
{
    GdlNetPad st;
    Merged m = all_in(5);

    joiner(998);
    CHECK_EQ(gdl_net_final_pad(999, 2, &st), -1);
    peer_pads(999, 1, 0);
    CHECK_EQ(gdl_net_final_pad(1000, 2, &st), 1);
    take_merged(999, &m);
    take_merged(1000, &m);
    CHECK_EQ(gdl_net_final_pad(1001, 2, &st), -1);
    peer_pads(1002, 1, 0);
    CHECK_EQ(gdl_net_final_pad(1001, 2, &st), -1);
    CHECK(gdl_net_final_pad(1002, 2, &st) == 1 && st.lx == 1002 && st.buttons == 1);
    CHECK(gdl_net_final_pad(1004, 2, &st) == 1 && st.lx == 1002);
    CHECK_EQ(gdl_net_final_pad(1002, 0, &st), -1); /* the host sends none of its own */
    CHECK_EQ(gdl_net_final_through(), 1000);
    CHECK_EQ(mates[2].have_through, 1000); /* 1001 still to come */
    peer_pads(1001, 2, 0);
    CHECK_EQ(mates[2].have_through, 1002);
    m = all_in(9);
    m.mask = 3; /* dropped from 1001 on */
    take_merged(1001, &m);
    CHECK_EQ(gdl_net_final_pad(1001, 2, &st), 0);
    /* Past the frames it is out of it isn't believed any more. */
    CHECK_EQ(gdl_net_final_pad(1002, 2, &st), -1);
}

/* The light time sync: a joiner the host waits for more than it waits for
 * the host holds its frames a little shorter, one whose pads are early a
 * little longer, and never by more than 2 ms. The other way round the two
 * would drift apart until every frame waits. */
static void time_sync(void)
{
    joiner(1000);
    sync_on = 1;
    host_lead = 1; /* its pads reach the host a frame ahead of need; the host's pads here three */
    final_through = 1003;
    for (int k = 0; k < 200; k++)
        join_sync(1000);
    join_sync(990);
    CHECK_EQ(sync_us, -1000);
    host_lead = -4;
    for (int k = 0; k < 200; k++)
        join_sync(1000);
    join_sync(990);
    CHECK_EQ(sync_us, -2000);
    host_lead = 3;
    for (int k = 0; k < 200; k++)
        join_sync(1000);
    join_sync(990);
    CHECK_EQ(sync_us, 0);
    host_lead = 9;
    for (int k = 0; k < 200; k++)
        join_sync(1000);
    join_sync(990);
    CHECK_EQ(sync_us, 2000);
}

/* The small readers ------------------------------------------------------------------- */

static void addresses(void)
{
    static const char *const bad[] = {"",          "host",           "1.2.3",        "1.2.3.256",
                                      "300.1.1.1", "1.2.3.4:0",      "1.2.3.4:65536", "1.2.3.4:80x",
                                      "1.2.3.-4",  "1.2.3.4:47474:1"};
    struct sockaddr_in a;

    CHECK_EQ(parse_ip("192.0.2.20", &a, 47474), 0);
    CHECK_EQ(ntohl(a.sin_addr.s_addr), 0xC0000214u);
    CHECK_EQ(ntohs(a.sin_port), 47474);
    CHECK_EQ(parse_ip("192.0.2.20:50000", &a, 47474), 0);
    CHECK_EQ(ntohs(a.sin_port), 50000);
    for (size_t k = 0; k < sizeof(bad) / sizeof(bad[0]); k++)
        CHECK(parse_ip(bad[k], &a, 47474) != 0);
    /* [net] server: its own port when none is given. */
    CHECK_EQ(resolve_server("198.51.100.3", &a), 0);
    CHECK_EQ(ntohs(a.sin_port), 47475);
    CHECK_EQ(resolve_server("198.51.100.3:9000", &a), 0);
    CHECK_EQ(ntohs(a.sin_port), 9000);
    CHECK(resolve_server("play.example:0", &a) != 0);
    CHECK(resolve_server("play.example:70000", &a) != 0);
    CHECK(resolve_server("play.example:port", &a) != 0);
}

/* The host's lobby panel can't be left with a setting the game has no
 * meaning for, wherever it came from. */
static void room_settings(void)
{
    GdlNetRoom r;
    char name[GDL_NET_ROOM_NAME_MAX];
    unsigned serial;

    host(2);
    memset(&r, 0, sizeof(r));
    r.max_players = 9;
    r.difficulty = 7;
    r.mp_mode = -1;
    r.locked = 5;
    r.listed = 1;
    r.name[0] = r.name[1] = 1000;
    r.name[2] = 99;
    peers[1].ready = peers[2].ready = 1;
    serial = room_serial;
    gdl_net_lobby_set(&r);
    CHECK(room_set.max_players == 4 && room_set.difficulty == 1 && room_set.mp_mode == 0);
    CHECK(room_set.locked == 1);
    CHECK(room_set.listed == 0); /* a LAN game has no public list */
    gdl_net_room_name(room_set.name, name, sizeof(name));
    CHECK(strcmp(name, "Frozen Spire 1") == 0);
    /* Nobody starts a game they didn't agree to: ready again for it. */
    CHECK(!peers[1].ready && !peers[2].ready);
    CHECK_EQ(room_serial, serial + 1);
    peers[1].ready = 1;
    r = room_set;
    gdl_net_lobby_set(&r); /* the same: nothing changed */
    CHECK(peers[1].ready && room_serial == serial + 1);
    r.max_players = 2;
    gdl_net_lobby_set(&r);
    CHECK_EQ(room_set.max_players, 2);
    r.max_players = 1;
    gdl_net_lobby_set(&r);
    CHECK_EQ(room_set.max_players, 4);
}

/* One of the server's list: its code's last letter, players, most, flags,
 * the host's round trip to the server. */
static size_t listed(unsigned char *b, size_t n, char last, int players, int most, int flags, int ms)
{
    unsigned char *e = b + n;

    memcpy(e, "ABCDE", 5);
    e[5] = (unsigned char)last;
    e[6] = (unsigned char)players;
    e[7] = (unsigned char)most;
    e[8] = (unsigned char)flags;
    e[9] = 1;
    e[10] = 0;
    memset(e + 11, 0, 5);
    e[16] = (unsigned char)ms;
    e[17] = (unsigned char)(ms >> 8);
    b[6 + 4]++;
    return n + S_ENTRY_PING;
}

/* Find a game's list: the rooms one can join first, the closer ones before
 * the farther, else as the server has them; and quick join takes the first,
 * never a game under way, a closed room or a full one. */
static void find_a_game(void)
{
    static GdlNetBrowse b;
    unsigned char p[6 + 5 + 8 * S_ENTRY_PING] = {'G', 'D', 'L', 'S', S_VERSION, S_ROOMS_PING};
    size_t n = 6 + 5;

    nt_reset();
    CHECK_EQ(gdl_net_browse_open(NULL), -1);
    memset(&b, 0, sizeof(b));
    CHECK_EQ(gdl_net_browse_open(&b), -1);
    p[6] = 7;
    n = listed(p, n, 'A', 2, 4, S_FLAG_PUBLIC | S_FLAG_IN_GAME, 10);
    n = listed(p, n, 'B', 1, 4, S_FLAG_PUBLIC | S_FLAG_LOCKED, 10);
    n = listed(p, n, 'C', 2, 2, S_FLAG_PUBLIC, 10);
    memset(&br, 0, sizeof(br));
    br.asked = 1;
    br.sent_us = clock_us;
    clock_us += 10000;
    browse_got(&b, p, n);
    CHECK(b.state == GDL_NET_BROWSE_LISTED && b.n == 3 && b.total == 7);
    CHECK_EQ(gdl_net_browse_open(&b), -1);
    n = listed(p, n, 'D', 3, 4, S_FLAG_PUBLIC, 0); /* no estimate */
    n = listed(p, n, 'E', 1, 4, S_FLAG_PUBLIC, 150);
    n = listed(p, n, 'F', 1, 4, S_FLAG_PUBLIC, 25);
    n = listed(p, n, 'G', 1, 4, S_FLAG_PUBLIC, 20);
    browse_got(&b, p, n);
    CHECK_EQ(b.n, 7);
    /* F and G are both four bars: a few ms don't move a room. */
    CHECK(b.rooms[0].code[5] == 'F' && b.rooms[1].code[5] == 'G' && b.rooms[2].code[5] == 'E' &&
          b.rooms[3].code[5] == 'D');
    CHECK_EQ(b.rooms[0].ping_ms, 25 + 10); /* the host's to the server and this console's */
    CHECK_EQ(b.rooms[3].ping_ms, 0);
    CHECK_EQ(gdl_net_browse_open(&b), 0);
    b.rooms[0].in_game = 1;
    b.rooms[1].locked = 1;
    b.rooms[2].players = 4;
    CHECK_EQ(gdl_net_browse_open(&b), 3);
}

/* Why a console wasn't let in, in the words the docs give. */
static void refusals(void)
{
    static const struct {
        int why;
        const char *title;
    } t[] = {{REFUSED_BUILD, "The host is on a different version"},
             {REFUSED_FULL, "The game is full"},
             {REFUSED_KEPT, "The last place is kept for a player"},
             {REFUSED_LOCKED, "The host closed this game"},
             {REFUSED_PLAYING, "The game has already started"},
             {REFUSED_REMOVED, "You were removed by the host"},
             {REFUSED_SETTING, "The host has other game settings"},
             {REFUSED_OLD_GAME, "Your game is out of date"},
             {REFUSED_HOST_LEFT, "The host ended the game"}};
    const char *line = "x", *lan;

    refuse(REFUSED_NONE);
    CHECK(gdl_net_refused(&line) == NULL && line == NULL);
    CHECK(gdl_net_refused(NULL) == NULL);
    snprintf(refused_line, sizeof(refused_line), "video is 0 on the host");
    for (size_t k = 0; k < sizeof(t) / sizeof(t[0]); k++) {
        const char *title;
        refuse(t[k].why);
        title = gdl_net_refused(&line);
        CHECK(title && strcmp(title, t[k].title) == 0);
        CHECK(line && line[0]);
    }
    refuse(REFUSED_SETTING);
    gdl_net_refused(&line);
    CHECK(strcmp(line, "video is 0 on the host") == 0); /* names the setting */
    /* Only online is there a room code to use again. */
    refuse(REFUSED_PLAYING);
    refused_online = 0;
    gdl_net_refused(&lan);
    CHECK(strstr(lan, "code") == NULL);
    refused_online = 1;
    gdl_net_refused(&line);
    CHECK(strstr(line, "room code") != NULL);
    refused_online = 0;
    refuse(REFUSED_NONE);
}

/* A console that took over tells the server nothing of the room until the
 * server says it is its own; a takeover the server never answered leaves
 * nothing behind: the lobby this console opens next says at once that it
 * isn't in a game. */
static int settings_said(void)
{
    unsigned n = out_n;

    out_last.n = 0;
    room_tick();
    if (out_n == n)
        return -1;
    CHECK(out_last.n > 16 && out_last.b[5] == S_SETTINGS);
    return (out_last.b[16] & S_FLAG_IN_GAME) != 0;
}

static void settings_after_a_takeover(void)
{
    /* The server's echo of the PROMOTE: the room's handle, this console's place. */
    const unsigned char echo[9] = {'G', 'D', 'L', 'S', S_VERSION, S_PROMOTE, 2, 1, 1};

    for (int answered = 0; answered < 2; answered++) {
        nt_reset();
        online = 1;
        mode = 1;
        room_state = 1;
        room_handle = 0x0102;
        room_peer = 1;
        promote_begin();
        CHECK_EQ(settings_said(), -1);
        CHECK_EQ(room_in_game, 0);
        if (answered) {
            online_control(echo, sizeof(echo));
            CHECK_EQ(settings_said(), 1);
        }
        /* A new lobby. */
        room_init();
        CHECK_EQ(settings_said(), 0);
        /* Back to the lobby from a game, the takeover never answered. */
        promote_begin();
        room_in_game = 1;
        rejoin_handoff(1);
        CHECK(out_last.n > 16 && out_last.b[5] == S_SETTINGS && !(out_last.b[16] & S_FLAG_IN_GAME));
    }
    /* A LAN has no server to tell. */
    nt_reset();
    mode = 1;
    promote_begin();
    CHECK(!promote_want);
    room_init();
    CHECK_EQ(settings_said(), -1);
    nt_reset();
}

/* What a held frame says --------------------------------------------------------- */

static unsigned said_player_3, said_other;

static void on_notice(const char *text, const char *line)
{
    (void)line;
    if (strcmp(text, "Waiting for player 3") == 0)
        said_player_3++;
    else if (said_other++ == 0)
        fprintf(stderr, "the held frame said \"%s\"\n", text);
}

/* Player 3 is gone and the host drops it at the timeout: in play (barrier 0)
 * or in a menu or a load (gdl_net_wait_final). The wait is over then, so
 * nothing is said about anyone else: "Waiting for another player" came up
 * for a moment when the notice was due just as the player was dropped. It is
 * due every 100 ms, so the drop is tried at each of them. */
static void dropped_while_waiting(int barrier)
{
    for (unsigned ms = 0; ms < 100; ms++) {
        host(2);
        frame_now = 50;
        timeout_us = 4000000u;
        final_through = 49;
        own_through = 60;
        peers[1].have_through = 60;
        peers[2].have_through = 49;
        peers[2].heard_us = clock_us - ms * 1000u;
        heard_from = 1u << 1;
        said_player_3 = said_other = 0;
        gdl_net_notice_hook = on_notice;
        if (barrier)
            gdl_net_wait_final(50);
        else
            host_frame(50);
        gdl_net_notice_hook = NULL;
        heard_from = 0;
        CHECK(peers[2].dropped && !peers[1].dropped);
        CHECK(final_through >= 50);
        CHECK(said_player_3 > 10);
        CHECK_EQ(said_other, 0);
    }
}

int main(void)
{
    round_trips();
    delay_table();
    delay_of_a_lobby();
    delay_at_the_start();
    start_waits_for_pings();
    lobby_pings();
    raise_wanted();
    raise_not_for_loads();
    raise_again();
    raise_fills();
    delay_for_a_late_player();
    waits_measured();
    gaps();
    hashes_compared();
    hashes_all_differ();
    hashes_no_way_back();
    player_one_counts_too();
    best_links();
    best_held();
    pads_make_frames();
    movie_waits_for_final_frames();
    merged_in_order();
    hints_from_a_joiner();
    time_sync();
    addresses();
    room_settings();
    find_a_game();
    refusals();
    settings_after_a_takeover();
    dropped_while_waiting(0);
    dropped_while_waiting(1);
    return check_result("net_delay");
}
