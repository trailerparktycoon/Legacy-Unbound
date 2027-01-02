/* net_frames: the pads of a network game (net.c, docs/netplay.md). Two to
 * four whole consoles (net_consoles.h) play over a made-up network that
 * loses, repeats, delays and reorders their packets, on a clock the test
 * moves. Only pads cross the network, so a single frame one console plays
 * with other pads, or with another player missing, splits the game for good.
 * Checked on every console and every frame, whatever happens to the network,
 * the players and the host:
 *   - a final frame has each player's pad as that player's hands had it,
 *     `delay` frames earlier, and the same players in it on every console;
 *   - what is final stays as it is, and a frame another joiner's pads only
 *     hint at never counts as final;
 *   - a raise of the delay comes at the same frame everywhere and loses no
 *     press and plays none twice. */
#include "net_consoles.h"

#include "../net_wire.h"

#include <stdlib.h>
#include <string.h>

#include "check.h"

/* The network ----------------------------------------------------------------- */

uint64_t world_us = 1000000u;
int world_moves[CONSOLES];

typedef struct Packet {
    uint64_t at;
    int next, from;
    size_t n;
    unsigned char b[NETW_MAX];
} Packet;
#define PACKETS 1024
static Packet air[PACKETS];
static int air_free, air_to[CONSOLES]; /* each console's packets on their way, the next one first; -1 none */

typedef struct Wire {
    uint32_t us, jitter_us; /* one way */
    unsigned lost, twice;   /* percent */
    int cut;
} Wire;
static Wire wire[CONSOLES][CONSOLES];
static int runs[CONSOLES]; /* 0: off, or out of the session */
static uint32_t rng;
static unsigned types_sent[CONSOLES][64], sent[CONSOLES];

static uint32_t rnd(uint32_t below)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return below ? rng % below : 0;
}

static void fly(int from, int to, int shown_from, const void *data, size_t n)
{
    const Wire *w = &wire[from][to];
    int copies = 1 + (rnd(100) < w->twice);

    while (copies--) {
        int k = air_free, *at = &air_to[to];
        uint32_t late = w->us + rnd(w->jitter_us + 1);
        int lost = rnd(100) < w->lost;
        if (w->cut || lost || !runs[to])
            continue;
        if (k < 0 || n > sizeof(air[0].b)) {
            CHECK(!"room for a packet on its way");
            return;
        }
        air_free = air[k].next;
        air[k].at = world_us + late;
        air[k].from = shown_from;
        air[k].n = n;
        memcpy(air[k].b, data, n);
        while (*at >= 0 && air[*at].at <= air[k].at)
            at = &air[*at].next;
        air[k].next = *at;
        *at = k;
    }
}

/* The server's part in who hosts a room, as server/relay.go has it: settings
 * only from the host; PROMOTE from any member of a room in a game; a game
 * starts with the places taken then as played in, and one that is over
 * forgets them. A newcomer gets the first free place nobody has played in,
 * else the first free one. */
#define CTL_LEAVE 7
#define CTL_SETTINGS 16
#define CTL_PROMOTE 19
#define CTL_IN_GAME 4
static struct {
    int on;
    int refuses;           /* it answers no PROMOTE */
    uint32_t settings_us;  /* SETTINGS take this much longer than the rest */
    int host, in_game;
    unsigned in, played;   /* places, masks */
    unsigned settings, not_in_game; /* the host's it took; those that ended the game */
    struct {
        uint64_t at;
        int from;
        size_t n;
        unsigned char b[64];
    } q[32];
    int nq;
} srv;

static int srv_newcomer(void)
{
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < CONSOLES; k++)
            if (k != srv.host && !((srv.in >> k) & 1) && (pass || !((srv.played >> k) & 1)))
                return k;
    return -1;
}

static void srv_takes(int from, const unsigned char *b, size_t n)
{
    int in_game = n > 16 && (b[16] & CTL_IN_GAME) != 0; /* after the handle and the key */

    switch (b[5]) {
    case CTL_LEAVE:
        if ((srv.in >> from) & 1 && srv.in_game)
            srv.played |= 1u << from;
        srv.in &= ~(1u << from);
        return;
    case CTL_PROMOTE:
        if (srv.refuses || !srv.in_game || !((srv.in >> from) & 1))
            return;
        if (from != srv.host)
            srv.in &= ~(1u << srv.host);
        srv.host = from;
        break;
    case CTL_SETTINGS:
        if (from != srv.host)
            return;
        srv.settings++;
        if (in_game != srv.in_game) {
            srv.not_in_game += !in_game;
            srv.played = in_game ? srv.in : 0;
        }
        srv.in_game = in_game;
        break;
    default:
        return;
    }
    fly(from ? 0 : 1, from, WORLD_SERVER, b, n); /* echoed as it came */
}

static void srv_tick(void)
{
    for (;;) {
        int k = -1;
        for (int i = 0; i < srv.nq; i++)
            if (srv.q[i].at <= world_us && (k < 0 || srv.q[i].at < srv.q[k].at))
                k = i;
        if (k < 0)
            return;
        srv_takes(srv.q[k].from, srv.q[k].b, srv.q[k].n);
        srv.nq--;
        memmove(&srv.q[k], &srv.q[k + 1], (size_t)(srv.nq - k) * sizeof(srv.q[0]));
    }
}

static void srv_hears(int from, const unsigned char *b, size_t n)
{
    int type = n >= 6 ? b[5] : 0;

    if (!srv.on || (type != CTL_LEAVE && type != CTL_PROMOTE && type != CTL_SETTINGS))
        return;
    CHECK(srv.nq < 32 && n <= sizeof(srv.q[0].b));
    if (srv.nq >= 32 || n > sizeof(srv.q[0].b))
        return;
    srv.q[srv.nq].at = world_us + 20000u + (type == CTL_SETTINGS ? srv.settings_us : 0);
    srv.q[srv.nq].from = from;
    srv.q[srv.nq].n = n;
    memcpy(srv.q[srv.nq++].b, b, n);
}

void world_send(int from, int to, const void *data, size_t n)
{
    unsigned char b[NETW_MAX];

    CHECK(n <= NETW_MAX);
    sent[from]++;
    if (to == WORLD_SERVER) {
        /* The relay: 'R', the room, whom it is for; it arrives saying whom
         * it is from. Of the rest only what srv_takes knows is answered. */
        if (n >= 4 && memcmp(data, "GDLS", 4) == 0)
            srv_hears(from, data, n);
        if (n <= NETW_RELAY_PREFIX || n > sizeof(b) || ((const unsigned char *)data)[0] != 'R')
            return;
        memcpy(b, data, n);
        to = b[3];
        b[3] = (unsigned char)from;
        types_sent[from][b[NETW_RELAY_PREFIX + 5] & 63]++;
        fly(from, to, WORLD_SERVER, b, n);
        return;
    }
    CHECK(to >= 0 && to < CONSOLES && to != from);
    types_sent[from][((const unsigned char *)data)[5] & 63]++;
    fly(from, to, from, data, n);
}

int world_ready(int me)
{
    return air_to[me] >= 0 && air[air_to[me]].at <= world_us;
}

int world_recv(int me, void *buf, size_t cap, int *from)
{
    int k = air_to[me];

    if (!world_ready(me) || air[k].n > cap)
        return -1;
    memcpy(buf, air[k].b, air[k].n);
    *from = air[k].from;
    air_to[me] = air[k].next;
    air[k].next = air_free;
    air_free = k;
    return (int)air[k].n;
}

/* The players ------------------------------------------------------------------ */

static NetOpen how; /* the session's */

#define FRAMES 4000
static uint32_t holds_from[CONSOLES]; /* from this frame its player holds BACK and START (0 never) */

/* What player `port` presses at frame n: every bit from the two numbers, and
 * the frame and the player readable in the sticks. No BACK (with a direction
 * it is a quick chat, which takes the buttons out). */
static void hands(int port, uint32_t n, GdlNetPad *p)
{
    uint32_t x = (n + 7u) * 2654435761u ^ (uint32_t)(port + 1) * 0x9E3779B1u;

    x ^= x >> 15;
    memset(p, 0, sizeof(*p));
    p->lx = (int16_t)n;
    p->ly = (int16_t)(port + 1);
    if (holds_from[port] && n >= holds_from[port]) {
        p->buttons = 0x0030;
        return;
    }
    p->buttons = (uint16_t)(x & 0x0FDFu);
    for (int k = 0; k < 8; k++)
        p->analog[k] = (uint8_t)(x >> (k * 3));
    p->rx = (int16_t)(uint16_t)(x >> 16);
    p->ry = (int16_t)~n;
}

/* The pad as pad.c would give it, with bits no Xbox pad has set too: they
 * are the movies' (GDL_NET_MOVIE_BITS), and mustn't come from outside. A
 * frame reads it twice (the BACK and START hold, then its own); with
 * rollback, a frame run again after that finds the player's hands somewhere
 * else, and the pad already sent must stand. */
void world_pad(int me, uint32_t frame, GdlNetPad *p)
{
    static uint32_t last[CONSOLES];
    static unsigned reads[CONSOLES];

    if (last[me] != frame)
        reads[me] = 0;
    last[me] = frame;
    hands(me, frame, p);
    if (++reads[me] > 2 && how.window && !(p->buttons & 0x0020)) {
        p->buttons ^= 0x0FCFu;
        p->rx = 0;
    }
    p->buttons |= GDL_NET_MOVIE_BITS;
}

/* The game's state hash: the same on every console, but from spoil_from on
 * console spoil's while its game is off. */
static int spoil;
static uint32_t spoil_from;
uint64_t world_hash(int me, uint32_t frame)
{
    uint64_t h = (frame + 1ull) * 0x9E3779B97F4A7C15ull;
    return me == spoil && spoil_from && frame >= spoil_from ? h ^ 1 : h;
}

/* The consoles ------------------------------------------------------------------- */

static const NetConsole *const con[CONSOLES] = {&net_console_c0, &net_console_c1, &net_console_c2,
                                                &net_console_c3};
static const char *what; /* the case, for a failure's message */
static uint32_t at[CONSOLES];      /* the frame each is in */
static int over[CONSOLES];         /* its session ended */
static uint32_t final_seen[CONSOLES];
static unsigned hints[CONSOLES];
static int cut_off; /* 1: the first host is cut off from everyone: from there its frames are its own */
static uint32_t lockstep_from;     /* from this frame on nobody runs ahead (a menu, a load) */
static uint32_t lockstep_to;

/* What the first console to have a frame final got; the others must get the
 * same. */
static struct {
    int set;
    unsigned mask;
    GdlNetPad pad[CONSOLES];
} truth[FRAMES + 64];
/* The raises of the delay: the frame each came at, the delay from then on. */
static struct {
    uint32_t at;
    unsigned to;
} raises[8];
static int nraises, raises_seen[CONSOLES];
static unsigned delay_seen[CONSOLES];

#define SAID(cond)                                                                                   \
    do {                                                                                             \
        if (!(cond)) {                                                                               \
            if (check_failures < 40)                                                                 \
                fprintf(stderr, "%s:%d: %s: console %d, frame %u: CHECK failed: %s\n", __FILE__,     \
                        __LINE__, what, c, (unsigned)f, #cond);                                      \
            check_failures++;                                                                        \
        }                                                                                            \
    } while (0)

/* The frame whose hands play in frame f: `delay` frames earlier, and where a
 * raise put a frame in between, the last ones before it once more. 0: none
 * (the session's first frames have no pads). */
static uint32_t read_at(uint32_t f)
{
    unsigned d = how.delay;

    for (int k = 0; k < nraises; k++) {
        if (f < raises[k].at + d)
            break;
        if (f < raises[k].at + raises[k].to)
            return raises[k].at - 1;
        d = raises[k].to;
    }
    return f > d ? f - d : 0;
}

static void pad_of(int port, uint32_t f, GdlNetPad *p)
{
    uint32_t r = read_at(f);

    if (r)
        hands(port, r, p);
    else
        memset(p, 0, sizeof(*p));
}

/* Frames final on console c since the last look. */
static void take_finals(int c)
{
    uint32_t through = con[c]->final_through(), f = final_seen[c];

    SAID(through >= final_seen[c]);
    if (cut_off && c == 0) {
        final_seen[c] = through;
        return;
    }
    for (f = final_seen[c] + 1; f <= through && f < FRAMES; f++) {
        unsigned mask = 0;
        GdlNetPad pad[CONSOLES], want;
        for (int p = 0; p < CONSOLES; p++) {
            int r = con[c]->final_pad(f, p, &pad[p]);
            SAID(r == 0 || r == 1);
            mask |= (unsigned)(r == 1) << p;
            if (r != 1)
                continue;
            pad_of(p, f, &want);
            SAID(memcmp(&pad[p], &want, sizeof(want)) == 0);
        }
        if (!truth[f].set) {
            truth[f].set = 1;
            truth[f].mask = mask;
            memcpy(truth[f].pad, pad, sizeof(pad));
            /* Nobody comes in, and who is out stays out. */
            SAID((mask & ~(f > 1 && truth[f - 1].set ? truth[f - 1].mask : how.players)) == 0);
            continue;
        }
        SAID(mask == truth[f].mask);
        for (int p = 0; p < CONSOLES; p++)
            SAID(!((mask >> p) & 1) || memcmp(&pad[p], &truth[f].pad[p], sizeof(pad[p])) == 0);
    }
    if (through > final_seen[c])
        final_seen[c] = through;
    /* What was final stays so, for as long as rollback may ask. */
    f = through > 100 ? through - 100 : 1;
    for (int p = 0; p < CONSOLES && f < FRAMES; p++) {
        GdlNetPad st;
        int r = con[c]->final_pad(f, p, &st);
        SAID(truth[f].set && r == (int)((truth[f].mask >> p) & 1));
        SAID(r != 1 || memcmp(&st, &truth[f].pad[p], sizeof(st)) == 0);
    }
}

/* Frame f done on console c: what rollback.c and pad.c then ask. */
static void after_frame(int c, uint32_t f)
{
    NetLook l;
    GdlNetPad st, want;
    uint32_t through;
    int ahead = how.window;

    con[c]->look(&l);
    if (l.delay != delay_seen[c]) {
        int k = raises_seen[c]++;
        if (k == nraises && nraises < 8) {
            raises[k].at = f;
            raises[k].to = l.delay;
            nraises++;
        }
        /* The same raises at the same frames on every console. */
        SAID(k < nraises && raises[k].at == f && raises[k].to == l.delay);
        SAID(l.delay > delay_seen[c]);
        delay_seen[c] = l.delay;
    }
    take_finals(c);
    through = con[c]->final_through();
    /* A frame runs on final pads, or at most the window past them. */
    if (lockstep_from && f > lockstep_from && f <= lockstep_to)
        ahead = 0;
    SAID(through + (uint32_t)how.window >= f);
    SAID(ahead || through >= f || f == lockstep_from + 1);
    /* This console's own hands, known since they were read. */
    pad_of(c, f, &want);
    SAID(con[c]->own_pad(f, &st) == 1 && memcmp(&st, &want, sizeof(st)) == 0);
    SAID(con[c]->own_pad(f + l.delay + 1, &st) == -1);
    if (f <= through && f < FRAMES && !(cut_off && c == 0))
        for (int p = 0; p < CONSOLES; p++) {
            con[c]->state(p, &st);
            SAID(con[c]->connected(p) == (int)((truth[f].mask >> p) & 1));
            pad_of(p, f, &want);
            if (!((truth[f].mask >> p) & 1))
                memset(&want, 0, sizeof(want));
            SAID(memcmp(&st, &want, sizeof(st)) == 0);
        }
    /* Past the final frames another joiner's own pads may be known: that
     * player's hands at that frame or a little before it, never the host's
     * word that it is in. */
    for (uint32_t g = through + 1; g <= through + 4; g++)
        for (int p = 0; p < CONSOLES; p++) {
            int r = con[c]->final_pad(g, p, &st);
            SAID(r == -1 || r == 1);
            if (r != 1)
                continue;
            hints[c]++;
            SAID(p != c && p != (int)l.host_port && ((how.players >> p) & 1));
            SAID(st.ly == p + 1 && (uint32_t)(uint16_t)st.lx <= read_at(g) &&
                 (uint32_t)(uint16_t)st.lx >= read_at(through));
            hands(p, (uint32_t)(uint16_t)st.lx, &want);
            SAID(memcmp(&st, &want, sizeof(st)) == 0);
        }
    /* rollback.c, at the frame's end. */
    con[c]->run_ahead(lockstep_from && f >= lockstep_from && f < lockstep_to ? 0 : how.window);
}

/* Everyone loads a level after this frame (0 nobody), and who is past
 * rollback's barrier there. */
static uint32_t load_at;
static int loaded[CONSOLES];

/* 4 ms for everyone. */
#define TICK_MS 4
static void tick(void)
{
    world_us += TICK_MS * 1000;
    srv_tick();
    for (int c = 0; c < CONSOLES; c++) {
        uint32_t f = load_at;
        int r;
        if (!runs[c])
            continue;
        if (load_at && at[c] == load_at + 1 && !loaded[c]) {
            loaded[c] = con[c]->wait_final(load_at) == NET_RAN;
            take_finals(c);
            SAID(!loaded[c] || final_seen[c] >= load_at);
            continue;
        }
        r = con[c]->frame(at[c]);
        if (r == NET_RAN) {
            after_frame(c, at[c]);
            at[c]++;
        } else if (r == NET_OVER) {
            runs[c] = 0;
            over[c] = 1;
        }
    }
}

/* Until every console still playing (and not cut off) has done frame n. */
static void play_to(uint32_t n)
{
    uint64_t give_up = world_us + 120000000u;

    for (;;) {
        int c = -1;
        for (int k = 0; k < CONSOLES; k++)
            if (runs[k] && at[k] <= n && !(cut_off && k == 0))
                c = k;
        if (c < 0)
            return;
        if (world_us > give_up || check_failures > 200) {
            uint32_t f = at[c];
            SAID(!"the game goes on");
            return;
        }
        tick();
    }
}

static void pass(uint32_t ms)
{
    for (uint32_t k = 0; k < ms; k += TICK_MS)
        tick();
}

static void links_all(uint32_t us, uint32_t jitter_us, unsigned lost, unsigned twice)
{
    for (int a = 0; a < CONSOLES; a++)
        for (int b = 0; b < CONSOLES; b++) {
            wire[a][b].us = us;
            wire[a][b].jitter_us = jitter_us;
            wire[a][b].lost = lost;
            wire[a][b].twice = twice;
            wire[a][b].cut = 0;
        }
}

static void pair(int a, int b, uint32_t us)
{
    wire[a][b].us = wire[b][a].us = us;
}

/* A session of `players` consoles from its first frame. */
static void start(const char *name, int players, unsigned delay, int window)
{
    what = name;
    printf("-- %s\n", name);
    memset(&how, 0, sizeof(how));
    how.players = (1u << players) - 1;
    how.delay = delay;
    how.window = window;
    how.mesh = 1;
    how.timeout_s = 20;
    rng = 0x2545F491u;
    memset(truth, 0, sizeof(truth));
    memset(sent, 0, sizeof(sent));
    memset(types_sent, 0, sizeof(types_sent));
    memset(holds_from, 0, sizeof(holds_from));
    memset(world_moves, 0, sizeof(world_moves));
    memset(raises_seen, 0, sizeof(raises_seen));
    nraises = 0;
    spoil_from = 0;
    cut_off = 0;
    memset(&srv, 0, sizeof(srv));
    lockstep_from = lockstep_to = 0;
    load_at = 0;
    for (int k = 0; k < PACKETS; k++)
        air[k].next = k + 1 < PACKETS ? k + 1 : -1;
    air_free = 0;
    links_all(5000, 0, 0, 0);
}

static void begin(void)
{
    world_us += 1000000u;
    for (int c = 0; c < CONSOLES; c++) {
        air_to[c] = -1;
        runs[c] = (how.players >> c) & 1;
        over[c] = 0;
        at[c] = 1;
        final_seen[c] = 0;
        hints[c] = 0;
        delay_seen[c] = how.delay;
        if (runs[c]) {
            con[c]->open(&how);
            con[c]->run_ahead(how.window);
        }
    }
}

/* The first frame player p isn't in; 0 when it is in all of them so far. */
static uint32_t out_from(int p)
{
    for (uint32_t f = 1; f < FRAMES && truth[f].set; f++)
        if (!((truth[f].mask >> p) & 1))
            return f;
    return 0;
}

static NetLook look(int c)
{
    NetLook l;
    con[c]->look(&l);
    return l;
}

/* Cases ----------------------------------------------------------------------------- */

/* Four players far apart on a bad network: a sixth of the packets lost, some
 * twice, most out of order. 256 frames of pads are kept, so the ring goes
 * round four times. */
static void bad_network(void)
{
    start("bad network", 4, 4, 4);
    links_all(35000, 40000, 16, 10);
    begin();
    play_to(1100);
    for (int c = 0; c < 4; c++) {
        uint32_t f = 1100;
        SAID(final_seen[c] >= 1100 - 4);
    }
    CHECK(out_from(0) == 0 && out_from(1) == 0 && out_from(2) == 0 && out_from(3) == 0);
    CHECK(nraises == 0);
    /* The mesh was of use, on each joiner; the host has no hints. */
    CHECK(hints[0] == 0 && hints[1] > 100 && hints[2] > 100 && hints[3] > 100);
}

/* A LAN as it should be: 34 ms a frame, the game's own speed, for each
 * console, whatever the others do. */
static void good_network(void)
{
    uint64_t t0;

    start("a good network", 2, 2, 4);
    links_all(2000, 1000, 0, 0);
    begin();
    play_to(60);
    t0 = world_us;
    play_to(360);
    CHECK(world_us - t0 >= 300 * 33500u && world_us - t0 <= 300 * 34500u);
}

/* A router gives player 3 another port, and later the host: both are known
 * by their session key and place, not by where they send from, so nobody
 * drops out and nothing stands still for more than a moment. */
static void addresses_change(void)
{
    uint64_t t0;

    start("addresses change", 3, 3, 4);
    links_all(10000, 5000, 5, 0);
    begin();
    play_to(200);
    t0 = world_us;
    world_moves[2] = 1;
    play_to(400);
    world_moves[0] = 1;
    play_to(600);
    CHECK(world_us - t0 < 400 * 34000u + 1000000u);
    CHECK(out_from(0) == 0 && out_from(1) == 0 && out_from(2) == 0);
    CHECK(hints[1] > 50 && hints[2] > 50);
}

/* Without rollback (the tests' setting, and every menu and load with it): a
 * frame runs only on final pads, and joiners send each other nothing. */
static void lockstep(void)
{
    start("lockstep", 3, 3, 0);
    links_all(20000, 10000, 10, 5);
    begin();
    play_to(600);
    CHECK(hints[1] == 0 && hints[2] == 0);
    CHECK_EQ(types_sent[1][T_PEERPADS] + types_sent[2][T_PEERPADS], 0);
}

/* The host's packets stop reaching player 2 for a while: player 3's pads
 * still come straight, but not one frame more is final, and the console
 * stops the window past the last that was. */
static void host_out_of_reach(void)
{
    uint32_t through, f = 0;
    int c = 1;

    start("the host out of reach", 3, 2, 4);
    begin();
    play_to(200);
    wire[0][1].cut = 1;
    pass(20); /* what was on its way */
    through = con[1]->final_through();
    f = through;
    hints[1] = 0;
    pass(400);
    SAID(con[1]->final_through() == through);
    SAID(at[1] == through + 5); /* in the wait of the first frame past the window */
    SAID(hints[1] > 0);
    /* The other two went on until player 2's own pads ran out. */
    SAID(at[0] > through + 5 && at[2] > through + 5);
    wire[0][1].cut = 0;
    play_to(400);
}

/* No way between the two joiners: the pads come with the host's alone. */
static void no_mesh_path(void)
{
    start("no path between joiners", 3, 3, 4);
    links_all(20000, 5000, 5, 0);
    wire[1][2].cut = wire[2][1].cut = 1;
    begin();
    play_to(400);
    CHECK(hints[1] == 0 && hints[2] == 0);
}

/* Online with every link through the server: the joiners send each other no
 * pads (they go only over a direct path), and nobody comes near the server's
 * 200 packets a second from one console, past which it drops them: the
 * host with three joiners lost thousands once (net.c, "The relay's packet
 * rate"). */
static void through_the_server(void)
{
    uint64_t t0;

    start("through the server", 4, 4, 4);
    how.relayed = 1;
    links_all(20000, 4000, 2, 0);
    begin();
    t0 = world_us;
    play_to(600);
    CHECK(hints[1] == 0 && hints[2] == 0 && hints[3] == 0);
    for (int c = 0; c < 4; c++) {
        unsigned f = (unsigned)((uint64_t)sent[c] * 1000000u / (world_us - t0 + 1u));
        SAID(f < (c ? 80u : 140u));
        SAID(types_sent[c][T_PEERPADS] == 0);
    }
}

/* Player 4's console dies: the game waits, then goes on without it, out from
 * one frame everywhere. The host had lost it half a second before the
 * others did, so they hold pads of it for frames it isn't in: hints that
 * never come true. */
static void player_dies(void)
{
    uint32_t gone, f;
    int c = 1;

    start("a player's console dies", 4, 3, 4);
    how.timeout_s = 4;
    links_all(10000, 5000, 5, 0);
    begin();
    play_to(300);
    wire[3][0].cut = 1;
    pass(500);
    runs[3] = 0;
    play_to(700);
    gone = out_from(3);
    f = gone;
    SAID(gone > 300 && gone <= 300 + 3 + 20);
    SAID(gone < at[3] + 3); /* it had read, and sent the others, pads for frames past that */
    CHECK(out_from(0) == 0 && out_from(1) == 0 && out_from(2) == 0);
    CHECK(!over[0] && !over[1] && !over[2]);
}

/* Player 3's console dies in a menu, where every frame waits at its end for
 * everyone's pads (rollback.c, the lockstep frames). Once the player is out
 * the others go straight on: no frame after it takes them longer than a few
 * packets' way, whenever between two of the host's looks it goes. */
static void player_dies_in_a_menu(void)
{
    static const uint32_t gone_at = 60;
    int c = 0;

    for (int phase = 0; phase < 16; phase++) {
        int waits[CONSOLES] = {0};
        uint64_t since[CONSOLES], longest = 0;
        uint32_t f = 0;

        start("a player's console dies in a menu", 3, 2, 4);
        how.timeout_s = 4;
        links_all((uint32_t)(500 + phase * 700), 0, 0, 0);
        begin();
        for (c = 0; c < 3; c++)
            since[c] = world_us;
        for (uint64_t give_up = world_us + 20000000u; (at[0] < 400 || at[1] < 400) && world_us < give_up;) {
            world_us += (uint64_t)(1 + phase) * 1000u;
            for (c = 0; c < 3; c++) {
                if (c == 2 && at[c] == gone_at)
                    runs[c] = 0;
                if (!runs[c])
                    continue;
                if (!waits[c]) {
                    if (con[c]->frame(at[c]) != NET_RAN)
                        continue;
                    waits[c] = 1;
                }
                if (con[c]->wait_final(at[c]) != NET_RAN)
                    continue;
                waits[c] = 0;
                take_finals(c);
                if (at[c] > gone_at + 2 && world_us - since[c] > longest && truth[at[c] - 1].set &&
                    truth[at[c] - 1].mask == 3)
                    longest = world_us - since[c];
                since[c] = world_us;
                at[c]++;
            }
        }
        c = 0;
        f = at[0];
        SAID(at[0] >= 400 && at[1] >= 400 && !over[0] && !over[1]);
        SAID(out_from(2) >= gone_at && out_from(2) <= gone_at + 3);
        SAID(longest < 150000u);
    }
}

/* Player 3 holds BACK and START: after two seconds it is out, back at its
 * start screen, and the others don't wait for it. */
static void player_leaves(void)
{
    uint32_t gone, f;
    int c = 2;

    start("a player leaves", 3, 3, 4);
    links_all(10000, 5000, 5, 0);
    begin();
    holds_from[2] = 300;
    play_to(300);
    pass(1900);
    f = at[2];
    SAID(!over[2]); /* not before the two seconds are up */
    pass(400);
    SAID(over[2] && look(2).end[0] == 0 && look(2).next[0] == 0);
    pass(500);
    gone = out_from(2);
    f = gone;
    /* Not a frame past the last pad it read (delay frames ahead). */
    SAID(gone > at[2] - 3 && gone <= at[2] + 3 + 1);
    SAID(at[0] > gone + 5 && at[1] > gone + 5);
    play_to(600);
    CHECK(out_from(0) == 0 && out_from(1) == 0);
}

/* Frames that keep waiting raise the delay, one frame at a time: every
 * console starts it at the same frame and plays its last pad once more
 * there (after_frame and read_at check both), also with a third of the
 * packets that say so lost. */
static void delay_raised(void)
{
    start("the delay raised", 3, 2, 4);
    how.raise_max = 4;
    links_all(20000, 20000, 33, 5);
    begin();
    for (uint32_t n = 350; n <= 1000; n += 25) {
        play_to(n);
        con[0]->waited(n, 60000);
    }
    CHECK_EQ(nraises, 2);
    for (int c = 0; c < 3; c++) {
        uint32_t f = at[c];
        SAID(raises_seen[c] == 2 && look(c).delay == 4);
    }
    CHECK(raises[0].at > 375 && raises[0].at < 375 + 20);
    /* A new delay gets 300 frames before its waits count. */
    CHECK(raises[1].at > raises[0].at + 300);
}

/* The host leaves its game to the others: the lowest player left is the
 * host, for everyone, and the pads of the frames around it are each
 * player's own. */
static void host_leaves(void)
{
    uint32_t gone, f;
    int c = 1;

    start("the host leaves", 4, 3, 4);
    links_all(15000, 10000, 10, 5);
    begin();
    holds_from[0] = 300;
    play_to(300);
    pass(2500);
    CHECK(over[0]);
    play_to(800);
    gone = out_from(0);
    f = gone;
    SAID(gone > at[0] - 4 && gone <= at[0] + 3 + 1);
    CHECK(out_from(1) == 0 && out_from(2) == 0 && out_from(3) == 0);
    for (c = 1; c < 4; c++) {
        f = at[c];
        SAID(look(c).host_port == 1 && look(c).term == 1);
        SAID(look(c).host == (c == 1));
    }
}

/* Online, the host leaves its game to the others, and the new host's first
 * packets to the server come in the order they were sent (0) or the settings
 * after the PROMOTE (1), or the server moves nothing (2). It goes on
 * believing the room in a game, and gives a newcomer place 4, which nobody
 * has played in: the game turns one away from the old host's. */
static void host_leaves_online(int order)
{
    static const char *const names[3] = {"the host leaves online", "the host leaves online, the settings late",
                                         "the host leaves online, the server moves nothing"};
    int c = 1;
    uint32_t f;

    start(names[order], 3, 4, 4);
    how.relayed = 1;
    links_all(20000, 0, 0, 0);
    srv.on = 1;
    srv.in = srv.played = how.players;
    srv.in_game = 1;
    srv.settings_us = order == 1 ? 10000 : 0;
    srv.refuses = order == 2;
    begin();
    holds_from[0] = 300;
    play_to(300);
    pass(2500);
    CHECK(over[0]);
    play_to(800);
    f = at[c];
    SAID(look(1).host && look(1).term == 1 && look(2).host_port == 1);
    CHECK(srv.in_game);
    CHECK_EQ(srv.not_in_game, 0);
    CHECK_EQ(srv.host, (order == 2 ? 0 : 1));
    CHECK_EQ(srv.settings, (order == 2 ? 0 : 1)); /* the new host's, once the room was its own */
    CHECK_EQ(srv_newcomer(), 3);
}

/* The host's network goes mid-game, player 2 having heard less of its last
 * merged pads than the others: player 2 takes over with what they have, and
 * nobody plays a frame again with other pads. When the old host's network
 * comes back, before its timeout dropped the others or after, it hears the
 * game went on without it and stops. */
static void host_cut_off(int past_its_timeout)
{
    uint32_t gone, f;
    int c = 1;

    start(past_its_timeout ? "the host cut off for long" : "the host cut off", 4, 3, 4);
    links_all(15000, 10000, 5, 0);
    cut_off = 1;
    begin();
    play_to(300);
    wire[0][1].cut = 1; /* its last words to player 2 are lost */
    pass(120);
    for (int k = 1; k < 4; k++)
        wire[0][k].cut = wire[k][0].cut = 1;
    pass(60);
    f = final_seen[1];
    SAID(final_seen[2] > final_seen[1]);
    play_to(500);
    gone = out_from(0);
    f = gone;
    SAID(gone > 300 && gone <= at[0] + 3);
    CHECK(out_from(1) == 0 && out_from(2) == 0 && out_from(3) == 0);
    for (c = 1; c < 4; c++) {
        f = at[c];
        SAID(look(c).host_port == 1 && look(c).term == 1);
    }
    f = at[0];
    CHECK(at[0] < 330); /* it waits for the others, for its timeout */
    if (past_its_timeout) {
        pass(20000);
        CHECK(at[0] > f + 100); /* and then plays alone */
    }
    CHECK(!over[0]);
    links_all(15000, 10000, 5, 0);
    pass(2500);
    CHECK(over[0] && strcmp(look(0).end, "Connection lost") == 0);
    play_to(at[1] + 100);
}

/* The host's network comes back while the others choose a new host, at any
 * moment of that choice. Either it stays the host for everyone, or it hears
 * the game went on without it. A player that already told the new host where
 * its frames end never takes another one from the old host, which would
 * give it other pads than the rest (take_finals). */
static void host_back_mid_choice(void)
{
    int stayed = 0, replaced = 0;

    for (uint32_t ms = 3040; ms <= 3320; ms += 40) {
        uint32_t f;
        start("the host back while a new one is chosen", 3, 3, 4);
        links_all(10000, 0, 0, 0);
        pair(0, 1, 80000);
        pair(1, 2, 40000);
        cut_off = 1;
        begin();
        play_to(60);
        for (int k = 1; k < 3; k++)
            wire[0][k].cut = wire[k][0].cut = 1;
        pass(ms);
        for (int k = 1; k < 3; k++)
            wire[0][k].cut = wire[k][0].cut = 0;
        f = at[1];
        play_to(f + 60);
        pass(1000);
        CHECK(!over[1] && !over[2] && look(1).term == look(2).term);
        CHECK(look(1).term == 0 ? look(0).host && !over[0] : look(1).host && over[0]);
        stayed += look(1).term == 0;
        replaced += look(1).term == 1;
    }
    CHECK(stayed >= 2 && replaced >= 2);
}

/* Two players, and the host leaves: the other plays on alone. */
static void host_leaves_one(void)
{
    start("the host leaves one player", 2, 2, 4);
    begin();
    holds_from[0] = 100;
    play_to(100);
    pass(2500);
    CHECK(over[0]);
    play_to(400);
    CHECK(!over[1] && look(1).host && out_from(1) == 0 && out_from(0) > 100);
}

/* The network between two players is cut past the timeout. The joiner can't
 * tell a dead host from a cut wire: it waits for the host until then, and
 * goes on alone, as the host does. The network back, neither ends the
 * other's game. */
static void split_of_two(void)
{
    start("the network splits between two", 2, 3, 4);
    how.timeout_s = 6;
    links_all(10000, 5000, 5, 0);
    begin();
    play_to(200);
    wire[0][1].cut = wire[1][0].cut = 1;
    cut_off = 1; /* the host's frames are its own from here */
    pass(5000);
    CHECK(!over[1] && !look(1).host && look(1).term == 0);
    play_to(400);
    CHECK(!over[1] && look(1).host && look(1).term == 1);
    CHECK(out_from(1) == 0 && out_from(0) > 200 && out_from(0) < 220);
    wire[0][1].cut = wire[1][0].cut = 0;
    pass(5000);
    play_to(600);
    CHECK(!over[0] && look(0).host && look(0).term == 0);
    CHECK(!over[1] && look(1).host && look(1).term == 1);
}

/* The network splits, neither side hearing the other. Never two games go on:
 * of two against two only the part with the host does, and the others,
 * who can't tell a dead host from a cut wire, end after their timeout. */
static void network_split(int players, int side)
{
    uint32_t gone;

    start("the network splits, two and two", players, 3, 4);
    how.timeout_s = 6;
    links_all(10000, 5000, 5, 0);
    begin();
    play_to(200);
    for (int a = 0; a <= side; a++)
        for (int b = side + 1; b < players; b++)
            wire[a][b].cut = wire[b][a].cut = 1;
    pass(5000);
    for (int c = 0; c < players; c++) {
        uint32_t f = at[c];
        SAID(!over[c] && look(c).host == (c == 0) && look(c).term == 0);
    }
    pass(2000);
    for (int c = side + 1; c < players; c++) {
        uint32_t f = at[c];
        SAID(over[c] && strcmp(look(c).end, "Connection lost") == 0);
    }
    play_to(400);
    gone = out_from(side + 1);
    CHECK(gone > 200 && gone < 220);
    for (int c = 0; c <= side; c++)
        CHECK(!over[c] && out_from(c) == 0);
    for (int c = side + 1; c < players; c++)
        CHECK(out_from(c) == gone);
}

/* Best connection hosts: the host is far from player 3, player 2 is near
 * both. After 30 s of game time, at the next frame nobody runs ahead of,
 * player 2 is the host and all three play on. */
static void better_host(void)
{
    uint64_t t0;

    start("the best connection hosts", 3, 3, 4);
    how.best_host = 1;
    links_all(10000, 0, 0, 0);
    pair(0, 2, 45000);
    begin();
    /* A load before the 30 s are up moves nothing. */
    lockstep_from = 700;
    lockstep_to = 704;
    play_to(750);
    CHECK(look(0).host && look(0).term == 0);
    lockstep_from = 1000;
    lockstep_to = 1004;
    play_to(999);
    CHECK(look(0).host && look(0).term == 0);
    /* The round trip the players' links are judged by. */
    CHECK(look(1).mesh_ms[2] >= 20 && look(1).mesh_ms[2] <= 32);
    t0 = world_us;
    play_to(1100);
    CHECK(world_us - t0 < 101 * 34000u + 500000u); /* no longer than a load's own wait */
    for (int c = 0; c < 3; c++) {
        uint32_t f = at[c];
        SAID(look(c).host_port == 1 && look(c).term == 1 && !over[c]);
    }
    CHECK(out_from(0) == 0 && out_from(1) == 0 && out_from(2) == 0);
}

/* A level's load: every console waits at rollback's barrier until the pads
 * up to the last frame played are final, whatever it had guessed. The host's
 * place may move there too (a level started straight into play has no other
 * moment for it), with nobody dropped. */
static void loads(int moves)
{
    start(moves ? "the host's place moves at a load" : "loads", 3, 2, 4);
    how.best_host = moves ? 2 : 0;
    /* Links slow enough that the last frames played were guesses, and bad
     * enough that the barrier has to say things again. */
    links_all(60000, 10000, 30, 5);
    pair(0, 2, 110000);
    begin();
    for (uint32_t n = 100; n <= 400; n += 50) {
        load_at = n;
        memset(loaded, 0, sizeof(loaded));
        play_to(n + 20);
    }
    for (int c = 0; c < 3; c++) {
        uint32_t f = at[c];
        SAID(look(c).host_port == (moves ? 1u : 0u) && look(c).term == (moves ? 1u : 0u) && !over[c]);
        SAID(out_from(c) == 0);
    }
}

/* The player with the better links drops out before the host's place moves
 * to it, or while the host is handing it over: the game goes on for the
 * others with the host they have, and never waits for a host that is gone. */
static void better_host_drops(int handing_over)
{
    uint32_t gone;

    start(handing_over ? "the better host drops as it takes over" : "the better host drops first", 3, 3, 4);
    how.best_host = 2;
    how.timeout_s = 4;
    links_all(10000, 0, 0, 0);
    pair(0, 2, 45000);
    begin();
    play_to(200); /* two seconds have made player 2 the better host */
    if (handing_over) {
        lockstep_from = at[0] + 12;
        lockstep_to = lockstep_from + 4;
        play_to(lockstep_from - 2);
    }
    runs[1] = 0;
    pass(4500);
    gone = out_from(1);
    if (!handing_over) {
        lockstep_from = at[0] + 12;
        lockstep_to = lockstep_from + 4;
    }
    play_to(500);
    CHECK(gone > 200 && gone <= at[1] + 3);
    for (int c = 0; c < 3; c += 2) {
        uint32_t f = at[c];
        SAID(look(c).host_port == 0 && look(c).term == 0 && !over[c]);
    }
    CHECK(out_from(0) == 0 && out_from(2) == 0);
}

/* The host's place moved to player 2 (Best connection hosts), and player 2
 * then leaves too: the others, player 1 among them, go on with a new host
 * as they would have with the first one gone, and nobody is left behind. */
static void second_host_leaves(int players)
{
    uint32_t gone;

    start(players == 3 ? "the second host leaves two" : "the second host leaves three", players, 3, 4);
    how.best_host = 2;
    links_all(10000, 0, 0, 0);
    pair(0, 2, 45000);
    begin();
    lockstep_from = 100;
    lockstep_to = 104;
    play_to(200);
    for (int c = 0; c < players; c++) {
        uint32_t f = at[c];
        SAID(look(c).host_port == 1 && look(c).term == 1);
    }
    holds_from[1] = at[1] + 1;
    pass(2500);
    CHECK(over[1]);
    play_to(500);
    gone = out_from(1);
    CHECK(gone > 200 && gone <= at[1] + 4);
    for (int c = 0; c < players; c++) {
        uint32_t f = at[c];
        SAID(c == 1 || (look(c).host_port == 0 && look(c).term == 2 && !over[c] && out_from(c) == 0));
    }
}

/* A movie ends on every console at the same frame: the one whose pads say
 * everyone is done with it, however far apart the consoles finished. The
 * game never sees the bits that say so (after_frame compares whole pads:
 * the bits come from outside there too). */
static void movies(void)
{
    static const uint32_t done_at[2][3] = {{210, 260, 233}, {301, 300, 340}};
    uint32_t ended[2][3];

    start("movies", 3, 3, 0);
    links_all(20000, 10000, 10, 0);
    begin();
    memset(ended, 0, sizeof(ended));
    for (int m = 0; m < 2; m++) {
        uint32_t from = m ? 295 : 200;
        play_to(from - 1);
        for (int c = 0; c < 3; c++) {
            con[c]->movie_begin();
            CHECK(!con[c]->movie_all_done());
        }
        for (uint32_t n = from; n < from + 80; n++) {
            play_to(n);
            for (int c = 0; c < 3; c++) {
                uint32_t f = n;
                SAID(at[c] == n + 1);
                if (con[c]->movie_all_done() && !ended[m][c])
                    ended[m][c] = n;
                if (n == done_at[m][c])
                    con[c]->movie_done();
            }
        }
        for (int c = 0; c < 3; c++)
            con[c]->movie_end();
        CHECK(ended[m][0] == ended[m][1] && ended[m][0] == ended[m][2]);
    }
    /* The last to finish says so in the pad it reads at the next frame. */
    CHECK_EQ(ended[0][0], 260 + 1 + 3);
    CHECK_EQ(ended[1][0], 340 + 1 + 3);
}

/* A game that came apart: only that player's console is asked to run its
 * frames again, from the last frame that was still right; once its hashes
 * match again the session goes on, with no word of a desync. */
static void came_apart(void)
{
    uint32_t from = 0, f = 0;
    int c = 2;

    start("a game that came apart", 3, 3, 4);
    how.hashes = 1;
    links_all(20000, 10000, 20, 10);
    begin();
    spoil = 2;
    spoil_from = 400;
    play_to(400);
    /* Lost packets lose hashes: that is no difference. */
    CHECK(look(0).checks > 10 && look(0).desync_frame == UINT32_MAX);
    CHECK(!con[1]->resync_wanted(&from) && !con[2]->resync_wanted(&from));
    play_to(480);
    CHECK(!con[1]->resync_wanted(&from) && !con[0]->resync_wanted(&from));
    SAID(con[2]->resync_wanted(&from));
    CHECK(from >= 330 && from <= 390 && from % 30 == 0);
    spoil_from = 0; /* rollback.c ran the frames again */
    con[2]->resynced(1);
    play_to(700);
    CHECK_EQ(look(0).resyncs, 1);
    for (c = 0; c < 3; c++)
        SAID(look(c).desync_frame == UINT32_MAX && !con[c]->resync_wanted(&from));
}

int main(void)
{
    good_network();
    bad_network();
    addresses_change();
    lockstep();
    host_out_of_reach();
    no_mesh_path();
    through_the_server();
    player_dies();
    player_dies_in_a_menu();
    player_leaves();
    delay_raised();
    host_leaves();
    host_leaves_online(0);
    host_leaves_online(1);
    host_leaves_online(2);
    host_cut_off(0);
    host_cut_off(1);
    host_back_mid_choice();
    host_leaves_one();
    split_of_two();
    network_split(4, 1);
    better_host();
    loads(0);
    loads(1);
    better_host_drops(0);
    better_host_drops(1);
    second_host_leaves(3);
    second_host_leaves(4);
    movies();
    came_apart();
    return check_result("net_frames");
}
