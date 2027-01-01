/* Fuzzing the game's packet handling (src/platform/xdk/xapi/net.c) under
 * AddressSanitizer and UBSan (docs/online.md, "Hardening").
 *
 * net.c is included whole, so its static handlers can be driven directly.
 * Each input is a scenario byte and then datagrams (a length byte, then
 * that many bytes). They go over a real loopback socket into net.c's own
 * socket and through recv_one, then to the handler a console in that
 * scenario would call:
 *
 *   0 host in a session (host_packet, host_other), on a LAN
 *   1 a joiner in a session (join_packet)
 *   2 the host online: datagrams from the server (control and relayed)
 *   3 a joiner online, from the server
 *   4 online, straight from the other console (the punch path)
 *   5 the host's lobby on a LAN (host_lobby, until the lobby hook cancels)
 *   6 a joiner's lobby on a LAN (join_lobby)
 *   7 a joiner taking the host's place (its claim out, T_MIGRATE's answers)
 *   8 the host with a live copy open to player 2 and player 4 joining
 *     mid-game
 *   9 a joiner catching up with a game under way (cu_packet)
 *
 * With clang: -fsanitize=fuzzer,address,undefined (libFuzzer's main), from
 * the seeds this file's own main writes ("seeds <folder>").
 * With gcc (tools/scripts/netfuzz/netfuzz.sh): this file's own main, a
 * plain mutating loop over built-in seeds for a given time. */
#include <SDL.h>
#include <sys/select.h>

/* No wait is real: the clock moves on by as long instead. */
static uint64_t fz_ahead;
static uint64_t fz_counter(void)
{
    return SDL_GetPerformanceCounter() + fz_ahead;
}
static void fz_delay(Uint32 ms)
{
    fz_ahead += ms * 1000000ull;
}
static int fz_select(int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *tv)
{
    struct timeval none = {0, 0};
    int got = select(n, r, w, e, &none);
    if (got <= 0)
        fz_ahead += (uint64_t)tv->tv_sec * 1000000000u + (uint64_t)tv->tv_usec * 1000u;
    return got;
}

#define main net_c_has_no_main
#define select fz_select
#define SDL_Delay fz_delay
#define SDL_GetPerformanceCounter fz_counter
#include "../../../src/platform/xdk/xapi/net.c"
#undef main

#include <setjmp.h>
#include <sys/stat.h>
#include <unistd.h>

#define SCENS 10

/* The platform and game functions net.c calls. */
GdlConfig gdl_config;
static uint64_t fz_frame;
const char *gdl_setting(const char *env)
{
    return getenv(env);
}
const char *gdl_config_path(void)
{
    return ""; /* no gdl.ini: the last good server isn't kept */
}
int gdl_platform_poll(void)
{
    return 1;
}
uint64_t gdl_platform_set_vsync(int on)
{
    (void)on;
    return 0;
}
void gdl_clock_init(int fixed)
{
    (void)fixed;
}
void gdl_clock_set_frame_us(uint64_t us)
{
    (void)us;
}
uint64_t gdl_clock_frame(void)
{
    return fz_frame;
}
void gdl_pad_local_state(GdlNetPad *st)
{
    memset(st, 0, sizeof(*st));
}
void gdl_timer_mid_frame_now(void)
{
}
const char *gdl_net_server(void)
{
    return NULL;
}
const unsigned char *gdl_pad_keys(int *n)
{
    *n = 0;
    return NULL;
}
void gdl_char_name(const unsigned char *body, char out[9])
{
    (void)body;
    out[0] = 0;
}

/* The saves (savestore.c has tests of its own): a set is taken when it
 * starts as one, and one is made the whole length a set may have. */
static int fz_set_ok(const unsigned char *set, size_t len)
{
    return len >= GDL_STORE_HEAD && memcmp(set, "GDLS", 4) == 0 ? 0 : -1;
}
int gdl_store_load(const unsigned char *set, size_t len, unsigned seat)
{
    (void)seat;
    return fz_set_ok(set, len);
}
int gdl_store_load_late(const unsigned char *set, size_t len, unsigned seat)
{
    return gdl_store_load(set, len, seat);
}
int gdl_store_load_resume(const unsigned char *set, size_t len, unsigned seat)
{
    return gdl_store_load(set, len, seat);
}
size_t gdl_store_assign(unsigned char *out, const unsigned char *prefs, unsigned seats,
                        const unsigned char *const recs[4], const int nrecs[4])
{
    (void)prefs;
    (void)seats;
    memset(out, 0, GDL_STORE_MAX);
    memcpy(out, "GDLS", 4);
    for (int i = 0; i < 4; i++)
        if (nrecs[i] > 0)
            memcpy(out + GDL_STORE_HEAD, recs[i], (size_t)nrecs[i] * GDL_CHAR_RECORD);
    return GDL_STORE_HEAD;
}
int gdl_store_seat_set(unsigned seat, const unsigned char *recs, int n)
{
    static unsigned char seen[GDL_CHAR_SLOTS * GDL_CHAR_RECORD];
    (void)seat;
    memcpy(seen, recs, (size_t)n * GDL_CHAR_RECORD);
    return 0;
}
int gdl_store_seat_restore(unsigned seat, const unsigned char *recs, int n)
{
    return gdl_store_seat_set(seat, recs, n);
}
void gdl_store_resume_live(void)
{
}
void gdl_store_end(void)
{
}
/* The player's folder (own_path.c): none here, so nothing is kept in it. */
char *gdl_pref_path(void)
{
    return NULL;
}
int gdl_store_mine(unsigned seat, unsigned char *recs)
{
    (void)seat;
    (void)recs;
    return 0;
}
int gdl_store_own_prefs(unsigned char prefs[GDL_PREFS_SIZE])
{
    (void)prefs;
    return 0;
}
int gdl_store_file_of(int plyr, const char *xbox_path, unsigned char *buf, size_t max)
{
    (void)plyr;
    (void)xbox_path;
    (void)buf;
    (void)max;
    return -1;
}
static char fz_dir[256];
const char *gdl_xapi_user_dir(void)
{
    return fz_dir;
}
void gdl_xapi_user_dir_reset(void)
{
}
int gdl_host_mkdirs(const char *path)
{
    char p[1200];
    snprintf(p, sizeof(p), "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') {
            *s = 0;
            mkdir(p, 0700);
            *s = '/';
        }
    mkdir(p, 0700);
    return 0;
}

static sock_t fz_tx = BAD_SOCK;
static struct sockaddr_in fz_rx_addr, fz_tx_addr;
static jmp_buf fz_out;
static int fz_hook_calls, fz_hook_max;
static unsigned long fz_reached[4]; /* a game packet, another protocol, a lobby, an end */
static unsigned long fz_inputs[SCENS], fz_handled[SCENS]; /* by scenario */

static void fz_end(const char *title, const char *line)
{
    (void)title;
    (void)line;
    fz_reached[3]++;
    longjmp(fz_out, 1);
}

/* The session is over and the game goes back to its title: not here. */
static void fz_title(int code, const char *next)
{
    (void)code;
    (void)next;
    fz_reached[3]++;
    longjmp(fz_out, 1);
}

static int fz_lobby(const GdlNetLobby *l)
{
    (void)l;
    return ++fz_hook_calls >= fz_hook_max ? GDL_NET_CANCEL : GDL_NET_KEEP;
}

static void fz_setup(void)
{
    socklen_t l = sizeof(fz_rx_addr);
    static int once;
    if (once)
        return;
    once = 1;
    snprintf(fz_dir, sizeof(fz_dir), "/tmp/gdl-netfuzz-%d", (int)getpid());
    gdl_host_mkdirs(fz_dir);
    setenv("GDL_NET_BIND", "127.0.0.1", 1);
    open_socket(0);
    getsockname(sock, (struct sockaddr *)&fz_rx_addr, &l);
    fz_tx = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    memset(&fz_tx_addr, 0, sizeof(fz_tx_addr));
    fz_tx_addr.sin_family = AF_INET;
    fz_tx_addr.sin_addr.s_addr = htonl(0x7F000001u);
    bind(fz_tx, (struct sockaddr *)&fz_tx_addr, sizeof(fz_tx_addr));
    l = sizeof(fz_tx_addr);
    getsockname(fz_tx, (struct sockaddr *)&fz_tx_addr, &l);
    gdl_net_end_hook = fz_end;
    gdl_net_title_hook = fz_title;
    gdl_net_lobby_hook = fz_lobby;
    freopen("/dev/null", "w", stdout); /* net.c's log */
}

/* Empties the socket: nothing from one input reaches the next. */
static void fz_drain(void)
{
    unsigned char b[2048];
    while (recv(sock, (char *)b, sizeof(b), 0) > 0)
        ;
}

#define FZ_KEY 0x1122334455667788ull

/* The state a console has in the scenario, from zero. */
static void fz_state(int scen)
{
    memset(peers, 0, sizeof(peers));
    memset(links, 0, sizeof(links));
    memset(merged, 0, sizeof(merged));
    memset(&lobby, 0, sizeof(lobby));
    memset(&host_addr, 0, sizeof(host_addr));
    memset(mates, 0, sizeof(mates));
    memset(&hand, 0, sizeof(hand));
    hand.to = hand.cand = -1;
    memset(&mig, 0, sizeof(mig));
    mig.cand = -1;
    memset(&cp, 0, sizeof(cp));
    for (int i = 0; i < PORTS; i++) {
        copy_in_free(&cph[i].hashes);
        copy_out_free(&cph[i].pages);
        cph[i].result = 0;
    }
    copy_in_free(&cp_in);
    copy_out_free(&cp_out);
    free(cu.b);
    memset(&cu, 0, sizeof(cu));
    free(late.blob);
    memset(&late, 0, sizeof(late));
    late_forget();
    netlog_free(&sess_log);
    netlog_init(&sess_log, 0);
    log_on = 1;
    host_port = host_place = term = 0;
    raise_to = 0;
    start_mask = 7;
    active = scen < 5 || scen > 6;
    desync_frame = UINT32_MAX;
    desync_told = 0;
    host_bye = 0;
    host_gone_stop = 0;
    online = scen >= 2 && scen <= 4;
    mode = scen == 0 || scen == 2 || scen == 5 || scen == 8 ? 1 : 2;
    key = room_key = FZ_KEY;
    delay = 2;
    delay_auto = 1;
    my_peer = mode == 1 ? 0 : 1;
    local_port = mode == 1 ? 0 : 1;
    room_state = online ? 1 : 0;
    room_handle = 7;
    room_peer = my_peer;
    server_addr = fz_tx_addr; /* online: the server sends from here */
    final_through = own_through = input_through = host_acked = delay;
    for (uint32_t f = 0; f <= delay; f++) {
        merged[f].frame = f;
        merged[f].final = 1;
        merged[f].mask = 7;
    }
    for (int i = 1; i < 3; i++) {
        peers[i].used = 1;
        peers[i].have_through = peers[i].acked = delay;
        peers[i].heard_us = now_us();
        peers[i].in_us = now_us();
        if (online)
            stand_in(&peers[i].addr, (unsigned)i);
        else
            peers[i].addr = fz_tx_addr;
    }
    if (online)
        stand_in(&host_addr, 0);
    else
        host_addr = fz_tx_addr;
    host_heard_us = now_us();
    if (scen == 4) {
        /* The other console's direct address is the sender's. */
        server_addr.sin_port = htons(1);
        links[0].known = 1;
        links[0].pub = fz_tx_addr;
        links[0].path = GDL_NET_PATH_DIRECT;
        links[0].direct = fz_tx_addr;
    }
    if (scen == 1 || scen == 3) {
        /* The host's live copy goes to this console. */
        cp.seen = cp.serial = 1;
        cp.targets = 1u << local_port;
    } else if (scen == 7) {
        mig.on = 1;
        mig.cand = local_port;
        mates[2].known = 1;
        mates[2].addr = fz_tx_addr;
    } else if (scen == 8) {
        cp.open = 1;
        cp.serial = 1;
        cp.targets = 1u << 1;
        late.on = 1;
        late.seat = 3;
        late.serial = 1;
        late.addr = fz_tx_addr;
        late.heard_us = late.began_us = now_us();
    } else if (scen == 9) {
        cu.on = cu.live = 1;
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    int scen;
    const uint8_t *p = data, *end = data + size;
    int count = 0;

    fz_setup();
    if (size < 1)
        return 0;
    scen = data[0] % SCENS;
    fz_inputs[scen]++;
    p++;
    fz_drain();
    fz_state(scen);
    /* The datagrams. */
    while (p < end) {
        size_t n = *p++;
        if (n > (size_t)(end - p))
            n = (size_t)(end - p);
        sendto(fz_tx, (const char *)p, (int)n, 0, (struct sockaddr *)&fz_rx_addr, sizeof(fz_rx_addr));
        p += n;
        count++;
    }
    if (setjmp(fz_out) == 0) {
        if (scen == 5) {
            fz_hook_calls = 0;
            fz_hook_max = count + 1;
            fz_reached[2]++;
            host_lobby(0);
        } else if (scen == 6) {
            char a[32];
            fz_hook_calls = 0;
            fz_hook_max = count + 2;
            fz_reached[2]++;
            snprintf(a, sizeof(a), "127.0.0.1:%u", (unsigned)ntohs(fz_tx_addr.sin_port));
            join_lobby(a);
        } else {
            Buf in;
            NetHeader h;
            struct sockaddr_in from;
            int r, guard = 0;
            while (guard++ < 64 && (r = recv_one(&in, &h, &from, 0)) != 0) {
                fz_reached[0] += r == 1;
                fz_handled[scen] += r == 1;
                fz_reached[1] += r == -1;
                if (r == 1 && scen == 9)
                    cu_packet(&in, &h);
                else if (r == 1 && mode == 1)
                    host_packet(&in, &h, &from);
                else if (r == 1)
                    join_packet(&in, &h, &from);
                else if (r == -1 && mode == 1)
                    host_other(&h, &from);
            }
            if (mode == 1)
                host_finalize();
            else if (scen == 9)
                catchup_fill(final_through + 8);
        }
    }
    free(blob);
    blob = NULL;
    blob_len = 0;
    return 0;
}

#ifndef FUZZ_LIBFUZZER
/* gcc: no libFuzzer. Seeds, then random mutations of them and of inputs
 * that reached a new handler outcome, for FUZZ_SECS seconds. */
static size_t seed_pkt(uint8_t *o, int type, unsigned peer, const uint8_t *body, size_t bn)
{
    Buf b;
    netw_header(&b, (unsigned)type, peer, FZ_KEY);
    pbytes(&b, body, bn);
    memcpy(o, b.b, b.n);
    return b.n;
}

static size_t add(uint8_t *in, size_t at, const uint8_t *pkt, size_t n)
{
    if (n > 255)
        n = 255;
    in[at++] = (uint8_t)n;
    memcpy(in + at, pkt, n);
    return at + n;
}

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return (uint32_t)rng;
}

#define SEEDS 128
#define MAXIN 4096
static uint8_t pool[SEEDS * 4][MAXIN];
static size_t pool_n[SEEDS * 4];
static int pools, seeds_n; /* the first seeds_n are the seeds, never replaced */

static void keep(const uint8_t *d, size_t n)
{
    int k = pools < SEEDS * 4 ? pools++ : seeds_n + (int)(rnd() % (unsigned)(SEEDS * 4 - seeds_n));
    memcpy(pool[k], d, n);
    pool_n[k] = n;
}

static int mode_of(int scen)
{
    return scen == 0 || scen == 2 || scen == 5 || scen == 8 ? 1 : 2;
}

static void build_seeds(void)
{
    uint8_t pkt[1300], body[1200], in[MAXIN];

    /* Seeds: well-formed packets of each kind, in each scenario. */
    for (int scen = 0; scen < SCENS; scen++) {
        size_t at = 0, n;
        memset(body, 0, sizeof(body));
        in[at++] = (uint8_t)scen;
        body[0] = 3; /* ack, desync frame, lead, first, count... */
        n = seed_pkt(pkt, T_INPUT, 1, body, 30);
        at = add(in, at, pkt, n);
        n = seed_pkt(pkt, T_MERGED, 0, body, 40);
        at = add(in, at, pkt, n);
        n = seed_pkt(pkt, T_PONG, 1, body, 12);
        at = add(in, at, pkt, n);
        n = seed_pkt(pkt, T_PING, 0, body, NETW_PING_BYTES);
        at = add(in, at, pkt, n);
        {
            uint8_t hello[1 + NETW_HELLO_BUILD];
            size_t bl = strlen(GDL_NET_BUILD) > NETW_HELLO_BUILD ? NETW_HELLO_BUILD : strlen(GDL_NET_BUILD);
            hello[0] = (uint8_t)bl;
            memcpy(hello + 1, GDL_NET_BUILD, bl);
            n = seed_pkt(pkt, T_HELLO, NETW_NO_PEER, hello, 1 + bl);
        }
        at = add(in, at, pkt, n);
        n = seed_pkt(pkt, T_BLOB, 0, body, 12);
        at = add(in, at, pkt, n);
        n = seed_pkt(pkt, T_BYE, 1, (const uint8_t *)"\x01", 1);
        at = add(in, at, pkt, n);
        keep(in, at);
        /* The same game packets relayed by the server: 'R', the room (7),
         * where they came from (a joiner for the host, else the host). */
        {
            uint8_t rel[MAXIN];
            size_t ra = 1, q = 1;
            rel[0] = (uint8_t)scen;
            while (q < at && ra + 4 + 1 + in[q] < MAXIN) {
                size_t len = in[q];
                rel[ra++] = (uint8_t)(len + 4 > 255 ? 255 : len + 4);
                rel[ra++] = 'R';
                rel[ra++] = 7;
                rel[ra++] = 0;
                rel[ra++] = scen == 2 ? 1 : 0;
                memcpy(rel + ra, in + q + 1, len > 251 ? 251 : len);
                ra += len > 251 ? 251 : len;
                q += 1 + len;
            }
            keep(rel, ra);
        }
        /* One of every type there is, from another console: counts and
         * lengths small enough to be read. */
        for (int first = 1; first <= T_COPYDONE; first += 6) {
            at = 1;
            for (int t = first; t < first + 6 && t <= T_COPYDONE; t++) {
                unsigned peer = t == T_MIGRATE || t == T_PEERPADS ? 2u : mode_of(scen) == 1 ? 1u : 0u;
                memset(body, 0, sizeof(body));
                body[0] = body[1] = 1;
                body[4] = body[7] = 1;
                if (scen == 8 && t >= T_CHARS && t <= T_CHARSACK)
                    peer = 3;
                if (scen == 8 && (t == T_BLOBACK || t == T_LOGACK))
                    peer = 3;
                n = seed_pkt(pkt, t, peer, body, 120);
                at = add(in, at, pkt, n);
            }
            keep(in, at);
        }
        /* Online: the server's packets and relayed ones. */
        at = 1;
        memcpy(pkt, "GDLS\x01\x0d\x07\x00\x00\x7f\x00\x00\x01\x10\x00\x00\x00\x00\x00\x00\x00", 21);
        at = add(in, at, pkt, 21); /* INTRO */
        memcpy(pkt, "GDLS\x01\x0e\x01\x02\x03\x04\x05\x06\x07\x08", 14);
        at = add(in, at, pkt, 14); /* COOKIE */
        memcpy(pkt, "GDLS\x01\x09\x07\x00\x01\x7f\x00\x00\x01\x10\x00\x7f\x00\x00\x01\x11\x00", 21);
        at = add(in, at, pkt, 21); /* JOINED */
        pkt[0] = 'R';
        pkt[1] = 7;
        pkt[2] = 0;
        pkt[3] = 1;
        n = seed_pkt(pkt + 4, T_INPUT, 1, body, 30);
        at = add(in, at, pkt, n + 4);
        n = seed_pkt(pkt, T_PUNCH, 0, body, 1);
        at = add(in, at, pkt, n);
        /* Last: an ERROR ("not a member") closes the room for what follows. */
        memcpy(pkt, "GDLS\x01\x05\x07", 7);
        at = add(in, at, pkt, 7);
        keep(in, at);
    }
}

#ifndef FUZZ_NO_MAIN
int main(int argc, char **argv)
{
    unsigned secs = argc > 1 ? (unsigned)atoi(argv[1]) : 60;
    uint8_t in[MAXIN];
    time_t until = time(NULL) + secs;
    unsigned long runs = 0;

    build_seeds();
    seeds_n = pools;
    if (argc > 2 && strcmp(argv[1], "seeds") == 0) {
        for (int k = 0; k < pools; k++) {
            char path[512];
            FILE *f;
            snprintf(path, sizeof(path), "%s/seed-%03d", argv[2], k);
            if (!(f = fopen(path, "wb")) || fwrite(pool[k], 1, pool_n[k], f) != pool_n[k] || fclose(f) != 0)
                return 1;
        }
        return 0;
    }
    while (time(NULL) < until) {
        /* Half the time a seed itself, so the pool never drifts far. */
        const int k = (int)(rnd() % (unsigned)(rnd() % 2 ? seeds_n : pools));
        size_t n = pool_n[k];
        unsigned m = 1 + rnd() % 4;
        memcpy(in, pool[k], n);
        for (unsigned j = 0; j < m; j++) {
            unsigned what = rnd() % 6, at = n ? rnd() % (unsigned)n : 0;
            switch (what) {
            case 0: /* a byte */
                if (n)
                    in[at] = (uint8_t)rnd();
                break;
            case 1: /* a bit */
                if (n)
                    in[at] ^= (uint8_t)(1u << (rnd() % 8));
                break;
            case 2: /* an interesting value */
                if (n) {
                    static const uint8_t v[] = {0, 1, 0x7F, 0x80, 0xFF, 0xFE, 16, 255};
                    in[at] = v[rnd() % sizeof(v)];
                }
                break;
            case 3: /* cut */
                if (n > 2)
                    n = 1 + rnd() % (unsigned)(n - 1);
                break;
            case 4: /* grow */
                if (n + 64 < MAXIN) {
                    unsigned g = 1 + rnd() % 64;
                    for (unsigned q = 0; q < g; q++)
                        in[n++] = (uint8_t)rnd();
                }
                break;
            case 5: /* splice from another */
            {
                int o = (int)(rnd() % (unsigned)pools);
                size_t from = pool_n[o] ? rnd() % pool_n[o] : 0, len = pool_n[o] - from;
                if (at + len < MAXIN) {
                    memcpy(in + at, pool[o] + from, len);
                    if (at + len > n)
                        n = at + len;
                }
                break;
            }
            }
        }
        LLVMFuzzerTestOneInput(in, n);
        runs++;
        if (rnd() % 64 == 0)
            keep(in, n);
    }
    fprintf(stderr, "netfuzz: %lu inputs in %u s, no sanitizer report (game packets handled %lu, other protocol %lu, "
            "lobbies %lu, sessions ended %lu)\n", runs, secs, fz_reached[0], fz_reached[1], fz_reached[2], fz_reached[3]);
    for (int s = 0; s < SCENS; s++)
        fprintf(stderr, "netfuzz: scenario %d: %lu inputs, %lu game packets handled\n", s, fz_inputs[s], fz_handled[s]);
    return 0;
}
#endif
#endif
