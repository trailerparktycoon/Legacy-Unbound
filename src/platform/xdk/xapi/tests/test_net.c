/* net: LAN play's packets (net_wire.c). Protocol 5's header as bytes and
 * read back, other protocols and stray datagrams told apart, the answer an
 * old build gets, and every packet within the 1,200-byte cap. */
#include "../net_chat.h"
#include "../net_sim.h"
#include "../net_who.h"
#include "../net_wire.h"

#include <string.h>

#include "check.h"

static void header_bytes(void)
{
    NetBuf o, i;
    NetHeader h;
    static const unsigned char want[NETW_HEADER] = {'G', 'D', 'L', 'N', 7, T_MERGED, 3,
                                                    0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01};

    memset(&o, 0, sizeof(o));
    netw_header(&o, T_MERGED, 3, 0x0102030405060708ull);
    CHECK_EQ(o.n, NETW_HEADER);
    CHECK(memcmp(o.b, want, sizeof(want)) == 0);
    netw_p32(&o, 0xDEADBEEFu);
    CHECK_EQ(netw_parse(&i, o.b, o.n, &h), 1);
    CHECK_EQ(h.proto, 7);
    CHECK_EQ(h.type, T_MERGED);
    CHECK_EQ(h.peer, 3);
    CHECK(h.key == 0x0102030405060708ull);
    CHECK_EQ(i.left, 4);
    CHECK_EQ(netw_g32(&i), 0xDEADBEEFu);
    CHECK(!i.bad);
    netw_g8(&i);
    CHECK(i.bad); /* past the end */

    /* The host's own packets: peer 0; a joiner's before the welcome: none. */
    netw_header(&o, T_HELLO, NETW_NO_PEER, 0);
    CHECK_EQ(netw_parse(&i, o.b, o.n, &h), 1);
    CHECK_EQ(h.peer, NETW_NO_PEER);
    CHECK(h.key == 0);
}

static void not_ours(void)
{
    NetBuf i;
    NetHeader h;
    unsigned char p1[11] = {'G', 'D', 'L', 'N', 1, T_HELLO, 1, 2, 3, 4, 5};
    unsigned char p2[20] = {'G', 'D', 'L', 'N', 2, T_FIND};
    unsigned char p4[20] = {'G', 'D', 'L', 'N', 4, T_FIND};
    unsigned char p5[20] = {'G', 'D', 'L', 'N', 5, T_FIND};
    unsigned char p6[20] = {'G', 'D', 'L', 'N', 6, T_FIND};
    unsigned char p8[20] = {'G', 'D', 'L', 'N', 8, T_FIND};
    unsigned char junk[20] = {'X', 'D', 'L', 'N', 7, T_FIND};
    unsigned char shortp[14] = {'G', 'D', 'L', 'N', 7, T_FIND};

    /* Protocol 1 (the 32-bit session, no peer), 2 (before rollback's
     * window was agreed), 4 (before host migration), 5 (before joining
     * mid-game), 6 (before the live copy) and a newer one: -1, with the
     * protocol and type to answer by. */
    CHECK_EQ(netw_parse(&i, p1, sizeof(p1), &h), -1);
    CHECK_EQ(h.proto, 1);
    CHECK_EQ(h.type, T_HELLO);
    CHECK_EQ(netw_parse(&i, p2, sizeof(p2), &h), -1);
    CHECK_EQ(h.proto, 2);
    CHECK_EQ(netw_parse(&i, p4, sizeof(p4), &h), -1);
    CHECK_EQ(h.proto, 4);
    CHECK_EQ(netw_parse(&i, p5, sizeof(p5), &h), -1);
    CHECK_EQ(h.proto, 5);
    CHECK_EQ(netw_parse(&i, p6, sizeof(p6), &h), -1);
    CHECK_EQ(h.proto, 6);
    CHECK_EQ(netw_parse(&i, p8, sizeof(p8), &h), -1);
    CHECK_EQ(h.proto, 8);
    /* Not "GDLN", or cut short: dropped. */
    CHECK_EQ(netw_parse(&i, junk, sizeof(junk), &h), 0);
    CHECK_EQ(netw_parse(&i, shortp, sizeof(shortp), &h), 0);
    CHECK_EQ(netw_parse(&i, p1, 5, &h), 0);
}

static void proto1_answers(void)
{
    unsigned char out[16];
    size_t n;

    /* To an old joiner's find: protocol 1's T_HERE, so it says hello. */
    n = netw_proto1_answer(out, sizeof(out), T_FIND);
    CHECK_EQ(n, 12);
    CHECK(memcmp(out, "GDLN", 4) == 0);
    CHECK_EQ(out[4], 1);
    CHECK_EQ(out[5], T_HERE);
    /* To its hello: protocol 1's T_REJECT, reason 1 ("another build"),
     * 10 header bytes as protocol 1 had them. */
    n = netw_proto1_answer(out, sizeof(out), T_HELLO);
    CHECK_EQ(n, 11);
    CHECK_EQ(out[4], 1);
    CHECK_EQ(out[5], T_REJECT);
    CHECK_EQ(out[10], NETW_REJECT_BUILD);
    CHECK_EQ(netw_proto1_answer(out, sizeof(out), T_INPUT), 0);
    CHECK_EQ(netw_proto1_answer(out, 4, T_HELLO), 0);
}

static void size_cap(void)
{
    NetBuf o;
    GdlNetPad pad;
    unsigned char chunk[NETW_CHUNK];
    unsigned frames = 0;

    memset(&pad, 0x5A, sizeof(pad));
    memset(chunk, 0xA5, sizeof(chunk));
    CHECK_EQ(NETW_MAX, 1200);
    CHECK_EQ(sizeof(o.b), NETW_MAX);

    /* The largest T_BLOB: a full chunk. */
    netw_header(&o, T_BLOB, 0, 1);
    netw_p32(&o, 8u << 20);
    netw_p16(&o, 1);
    netw_p16(&o, 2);
    netw_p16(&o, NETW_CHUNK);
    netw_pbytes(&o, chunk, sizeof(chunk));
    CHECK(!o.full);
    CHECK(o.n <= NETW_MAX);
    CHECK_EQ(o.n, NETW_HEADER + NETW_BLOB_HEAD + NETW_CHUNK);

    /* The largest T_MERGED: 16 frames of four pads fit, as net.c's window
     * would send them... */
    netw_header(&o, T_MERGED, 0, 1);
    for (int k = 0; k < NETW_MERGED_HEAD; k++)
        netw_p8(&o, 0);
    while (frames < 16 && netw_room(&o) >= NETW_MERGED_FRAME(4)) {
        netw_p8(&o, 15);
        for (int p = 0; p < 4; p++)
            netw_ppad(&o, &pad);
        frames++;
    }
    CHECK_EQ(frames, 16);
    CHECK(!o.full);
    CHECK(o.n <= NETW_MAX);
    /* ...and no more frames fit: the byte cap stops the window first. */
    CHECK(netw_room(&o) < NETW_MERGED_FRAME(4));

    /* A write past the cap marks the packet, which send_to won't send, and
     * never writes past the buffer. */
    netw_header(&o, T_BLOB, 0, 1);
    netw_pbytes(&o, chunk, sizeof(chunk));
    CHECK(!o.full);
    netw_pbytes(&o, chunk, 200);
    CHECK(o.full);
    CHECK(o.n <= NETW_MAX);
    netw_header(&o, T_BLOB, 0, 1);
    CHECK(!o.full); /* a new packet starts clean */
    while (o.n < NETW_MAX)
        netw_p8(&o, 1);
    CHECK(!o.full);
    netw_p8(&o, 1);
    CHECK(o.full);
    CHECK_EQ(o.n, NETW_MAX);

    /* Online, behind the relay's prefix: 4 bytes less, so the datagram
     * through the server stays within NETW_MAX; 15 frames of four pads
     * fit then. */
    netw_header(&o, T_MERGED, 0, 1);
    o.lim = NETW_MAX - NETW_RELAY_PREFIX;
    for (int k = 0; k < NETW_MERGED_HEAD; k++)
        netw_p8(&o, 0);
    frames = 0;
    while (frames < 16 && netw_room(&o) >= NETW_MERGED_FRAME(4)) {
        netw_p8(&o, 15);
        for (int p = 0; p < 4; p++)
            netw_ppad(&o, &pad);
        frames++;
    }
    CHECK_EQ(frames, 15);
    CHECK(o.n + NETW_RELAY_PREFIX <= NETW_MAX);
    while (!o.full)
        netw_p8(&o, 1);
    CHECK_EQ(o.n, NETW_MAX - NETW_RELAY_PREFIX);
    netw_header(&o, T_BLOB, 0, 1);
    CHECK_EQ(o.lim, NETW_MAX); /* a new packet: the full size again */

    /* A pad is NETW_PAD_BYTES on the wire and reads back the same. */
    {
        NetBuf i;
        NetHeader h;
        GdlNetPad a, b;
        memset(&a, 0, sizeof(a));
        a.buttons = 0x1234;
        a.analog[0] = 255;
        a.lx = -32768;
        a.ry = 32767;
        netw_header(&o, T_INPUT, 1, 9);
        netw_ppad(&o, &a);
        CHECK_EQ(o.n, NETW_HEADER + NETW_PAD_BYTES);
        CHECK_EQ(netw_parse(&i, o.b, o.n, &h), 1);
        netw_gpad(&i, &b);
        CHECK(!i.bad);
        CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    }
}

/* The lobby's signal bars, at each edge. */
static void bars(void)
{
    CHECK_EQ(netw_bars(-1, 0), 0);
    CHECK_EQ(netw_bars(0, 0), 4);
    CHECK_EQ(netw_bars(39, 2), 4);
    CHECK_EQ(netw_bars(39, 3), 3);
    CHECK_EQ(netw_bars(40, 0), 3);
    CHECK_EQ(netw_bars(79, -1), 3);
    CHECK_EQ(netw_bars(80, 0), 2);
    CHECK_EQ(netw_bars(149, 50), 1);
    CHECK_EQ(netw_bars(150, 0), 1);
    CHECK_EQ(netw_bars(900, 100), 1);
}

/* The lobby's packets fit, and the new types and reasons keep the old
 * numbers in place. */
static void lobby_packets(void)
{
    NetBuf o;
    CHECK_EQ(T_PONG, 15);
    CHECK_EQ(T_READY, 16);
    CHECK_EQ(T_ROSTER, 17);
    CHECK_EQ(NETW_BYE_CANCEL, 5);
    CHECK_EQ(NETW_REJECT_PROTO, 3);
    netw_header(&o, T_ROSTER, 0, 1);
    for (int i = 0; i < NETW_ROSTER_BYTES; i++)
        netw_p8(&o, 0);
    CHECK_EQ(o.full, 0);
    CHECK_EQ((int)o.n, NETW_HEADER + NETW_ROSTER_BYTES);
    /* The room's settings after it (net.c, room_put). */
    CHECK_EQ(NETW_REJECT_LOCKED, 7);
    CHECK_EQ(NETW_REJECT_KEPT, 8);
    CHECK_EQ(NETW_ROOM_BYTES, 10);
    for (int i = 0; i < NETW_ROOM_BYTES + 1; i++)
        netw_p8(&o, 0);
    CHECK_EQ(o.full, 0);
    /* Protocol 4's mesh: the roster's addresses and round trips after the
     * settings, and a full window of peer pads, fit online too. */
    for (int i = 0; i < NETW_ROSTER_MESH_BYTES; i++)
        netw_p8(&o, 0);
    CHECK_EQ(o.full, 0);
    CHECK_EQ(T_CHARSACK, 19);
    CHECK_EQ(T_PEERPADS, 20);
    CHECK_EQ(NETW_PROTO, 7);
    CHECK_EQ(T_MIGRATE, 21);
    CHECK_EQ(NETW_BYE_HANDOVER, 8);
    netw_header(&o, T_PEERPADS, 1, 1);
    o.lim = NETW_MAX - NETW_RELAY_PREFIX;
    for (int i = 0; i < NETW_PEERPADS_HEAD + 16 * NETW_PAD_BYTES; i++)
        netw_p8(&o, 0);
    CHECK_EQ(o.full, 0);
}

/* A room's name: two words and a number from 1 to 99, whatever the
 * numbers that came (a stranger's room may send any). */
static void room_names(void)
{
    char s[64];
    netw_room_name(0, 0, 26, s, sizeof(s));
    CHECK(strcmp(s, "Iron Keep 27") == 0);
    netw_room_name(31, 31, 98, s, sizeof(s));
    CHECK(strcmp(s, "Mossy Shield 99") == 0);
    netw_room_name(0xFFFF, 32 + 1, 99, s, sizeof(s));
    CHECK(strcmp(s, "Mossy Tower 1") == 0);
    netw_room_name(1, 2, 3, s, 6);
    CHECK(strcmp(s, "Silve") == 0);
}

/* The sim settings (net_sim.c): a test environment for netsim_local. */
static const char *sim_env[8][2];

static const char *sim_get(const char *name)
{
    for (int i = 0; i < 8 && sim_env[i][0]; i++)
        if (strcmp(sim_env[i][0], name) == 0)
            return sim_env[i][1];
    return NULL;
}

static void sim(void)
{
    char host[NETS_MAX], join[NETS_MAX], env[40], hv[64], jv[64], v[64];

    /* Nothing set: movies on with a screen, skipped headless. */
    memset((void *)sim_env, 0, sizeof(sim_env));
    netsim_local(host, sizeof(host), sim_get, 0);
    CHECK(strcmp(host, "movies=1;start_wave=off;no_damage=0;video=1;rollback=1;rollback_window=4") == 0);
    netsim_local(join, sizeof(join), sim_get, 1);
    CHECK(strcmp(join, "movies=skip;start_wave=off;no_damage=0;video=1;rollback=1;rollback_window=4") == 0);
    /* Movies are the host's: they never keep a joiner out. */
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 0);
    CHECK(strcmp(netsim_get(join, "movies", v, sizeof(v)), "skip") == 0);
    sim_env[0][0] = "GDL_MOVIES";
    sim_env[0][1] = "0";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK(strcmp(netsim_get(join, "movies", v, sizeof(v)), "skip") == 0);
    sim_env[0][1] = "movieA1,opening";
    netsim_local(join, sizeof(join), sim_get, 1);
    CHECK(strcmp(netsim_get(join, "movies", v, sizeof(v)), "movieA1,opening") == 0);
    /* The start wave as the patch reads it (strtol, base 0); the same wave
     * written two ways is the same. */
    sim_env[0][0] = "GDL_START_WAVE";
    sim_env[0][1] = "0x203";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 1);
    CHECK(strcmp(env, "GDL_START_WAVE") == 0);
    CHECK(strcmp(hv, "off") == 0);
    CHECK(strcmp(jv, "0x203") == 0);
    CHECK(strcmp(netsim_value_of(join, "GDL_START_WAVE", v, sizeof(v)), "0x203") == 0);
    sim_env[0][1] = "515";
    netsim_local(host, sizeof(host), sim_get, 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 0);
    sim_env[0][1] = "0";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK(strcmp(netsim_get(join, "start_wave", v, sizeof(v)), "off") == 0);
    /* Rollback is always on; off only by a test setting on every console
     * (GDL_ROLLBACK=0): a console that differs is refused, by name. */
    memset((void *)sim_env, 0, sizeof(sim_env));
    netsim_local(host, sizeof(host), sim_get, 0);
    sim_env[0][0] = "GDL_ROLLBACK";
    sim_env[0][1] = "0";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK(strcmp(netsim_get(join, "rollback", v, sizeof(v)), "0") == 0);
    CHECK(strcmp(netsim_get(join, "rollback_window", v, sizeof(v)), "0") == 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 1);
    CHECK(strcmp(env, "GDL_ROLLBACK") == 0);
    sim_env[0][1] = "1";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 0);
    CHECK(strcmp(netsim_get(join, "rollback", v, sizeof(v)), "1") == 0);
    /* Its window, told too (the session takes every console's smallest):
     * this platform's own, or GDL_ROLLBACK_WINDOW. Windows that differ are
     * no refusal either. */
    CHECK(strcmp(netsim_get(join, "rollback_window", v, sizeof(v)), "4") == 0);
    sim_env[1][0] = "GDL_ROLLBACK_WINDOW";
    sim_env[1][1] = "2";
    netsim_local(host, sizeof(host), sim_get, 0);
    CHECK(strcmp(netsim_get(host, "rollback_window", v, sizeof(v)), "2") == 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 0);
    /* A local test run's ID (tools/scripts/netports.py): another run's
     * joiner is refused, by name. */
    memset((void *)sim_env, 0, sizeof(sim_env));
    sim_env[0][0] = "GDL_NET_TEST_ID";
    sim_env[0][1] = "1a2b";
    netsim_local(host, sizeof(host), sim_get, 0);
    sim_env[0][1] = "3c4d";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 1);
    CHECK(strcmp(env, "GDL_NET_TEST_ID") == 0);
    sim_env[0][1] = "1a2b";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 0);
    /* No damage and the video standard must match too; a bad standard is
     * NTSC-M, as XGetVideoStandard takes it. */
    memset((void *)sim_env, 0, sizeof(sim_env));
    netsim_local(host, sizeof(host), sim_get, 0);
    sim_env[0][0] = "GDL_NO_DAMAGE";
    sim_env[0][1] = "1";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 1);
    CHECK(strcmp(env, "GDL_NO_DAMAGE") == 0);
    sim_env[0][0] = "GDL_VIDEO_STANDARD";
    sim_env[0][1] = "9";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 0);
    sim_env[0][1] = "3";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK_EQ(netsim_differs(host, join, env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 1);
    CHECK(strcmp(env, "GDL_VIDEO_STANDARD") == 0);
    /* A joiner from a build without the field (GDL_NET_ANY_BUILD): told
     * what the host has. A value can't break the format. */
    CHECK_EQ(netsim_differs(host, "", env, sizeof(env), hv, sizeof(hv), jv, sizeof(jv)), 1);
    CHECK(strcmp(jv, "(none)") == 0);
    sim_env[0][0] = "GDL_MOVIES";
    sim_env[0][1] = "a;b=c";
    netsim_local(join, sizeof(join), sim_get, 0);
    CHECK(strcmp(netsim_get(join, "movies", v, sizeof(v)), "a_b_c") == 0);
    CHECK((int)strlen(join) < NETS_MAX);
}

/* Lobby pings: exact, halved, or dropped after a stall (a 4.4 s stall in a
 * LAN lobby once counted as a 2.2 s round trip, 2026-12-03). */
static void ping_samples(void)
{
    int clean = -1;

    CHECK_EQ(netw_ping_sample(10600, 500, &clean), 10600u);
    CHECK_EQ(clean, 1);
    CHECK_EQ(netw_ping_sample(40000, 30000, &clean), 25000u);
    CHECK_EQ(clean, 0);
    CHECK_EQ(netw_ping_sample(5000, 30000, &clean), 0u);
    CHECK_EQ(netw_ping_sample(4420000, 4410000, &clean), UINT32_MAX);
    CHECK_EQ(netw_ping_sample(150000, NETW_PING_HELD_MAX_US, &clean), 100000u);
    CHECK_EQ(netw_ping_sample(150000, NETW_PING_HELD_MAX_US + 1, &clean), UINT32_MAX);
}

/* Quick chat (net_chat.h): the combos come out of the pad, a held button
 * stays out until let go, F keys, the rate limit, the bytes (bad ones
 * dropped) and copies shown once. */
static void quick_chat(void)
{
    NetcInput in;
    NetcRate r;
    NetcSeen seen;
    GdlNetPad p;
    unsigned char b[NETC_BYTES], bad[NETC_BYTES];
    int port, phrase;
    unsigned serial;

    memset(&in, 0, sizeof(in));
    memset(&p, 0, sizeof(p));
    CHECK(strcmp(netc_phrase(0), "Need food!") == 0);
    CHECK(strcmp(netc_phrase(4), "Good game") == 0);
    CHECK(netc_phrase(5) == NULL && netc_phrase(-1) == NULL);

    /* The D-pad alone reaches the game. */
    p.buttons = 0x0004; /* left */
    CHECK_EQ(netc_input(&in, &p, 0), -1);
    CHECK_EQ(p.buttons, 0x0004);
    /* Back held: the D-pad already down is taken out, says nothing. */
    p.buttons = 0x0024;
    CHECK_EQ(netc_input(&in, &p, 0), -1);
    CHECK_EQ(p.buttons, 0x0020);
    p.buttons = 0;
    netc_input(&in, &p, 0);
    /* Back + up: phrase 0, the up press never in the pad. */
    p.buttons = 0x0020;
    CHECK_EQ(netc_input(&in, &p, 0), -1);
    p.buttons = 0x0021;
    CHECK_EQ(netc_input(&in, &p, 0), 0);
    CHECK_EQ(p.buttons, 0x0020);
    /* Held: once only. Back let go first: up stays out until let go. */
    p.buttons = 0x0021;
    CHECK_EQ(netc_input(&in, &p, 0), -1);
    p.buttons = 0x0001;
    CHECK_EQ(netc_input(&in, &p, 0), -1);
    CHECK_EQ(p.buttons, 0);
    p.buttons = 0;
    netc_input(&in, &p, 0);
    p.buttons = 0x0001;
    netc_input(&in, &p, 0);
    CHECK_EQ(p.buttons, 0x0001); /* a new press goes through */
    /* Right, down, left, Y. */
    p.buttons = 0x0028;
    memset(&in, 0, sizeof(in));
    CHECK_EQ(netc_input(&in, &p, 0), 1);
    p.buttons = 0x0022;
    memset(&in, 0, sizeof(in));
    CHECK_EQ(netc_input(&in, &p, 0), 2);
    p.buttons = 0x0024;
    memset(&in, 0, sizeof(in));
    CHECK_EQ(netc_input(&in, &p, 0), 3);
    p.buttons = 0x0020;
    p.analog[3] = 200;
    p.analog[0] = 200;
    memset(&in, 0, sizeof(in));
    CHECK_EQ(netc_input(&in, &p, 0), 4);
    CHECK_EQ(p.analog[3], 0);
    CHECK_EQ(p.analog[0], 200); /* A is not part of it */
    /* F keys: F3 is phrase 2, once per press; the pad untouched. */
    memset(&in, 0, sizeof(in));
    memset(&p, 0, sizeof(p));
    p.buttons = 0x0001;
    CHECK_EQ(netc_input(&in, &p, 4), 2);
    CHECK_EQ(p.buttons, 0x0001);
    CHECK_EQ(netc_input(&in, &p, 4), -1);
    CHECK_EQ(netc_input(&in, &p, 0x14), 4);

    /* One message a NETC_GAP_US. */
    memset(&r, 0, sizeof(r));
    CHECK(netc_rate_ok(&r, 1000));
    CHECK(!netc_rate_ok(&r, 1000 + NETC_GAP_US - 1));
    CHECK(netc_rate_ok(&r, 1000 + NETC_GAP_US));

    /* The bytes. */
    netc_put(b, 2, 0x1A5, 3);
    CHECK(netc_get(b, sizeof(b), &port, &serial, &phrase));
    CHECK_EQ(port, 2);
    CHECK_EQ(serial, 0xA5u);
    CHECK_EQ(phrase, 3);
    CHECK(!netc_get(b, 2, &port, &serial, &phrase));
    memcpy(bad, b, sizeof(b));
    bad[0] = 4;
    CHECK(!netc_get(bad, sizeof(bad), &port, &serial, &phrase));
    memcpy(bad, b, sizeof(b));
    bad[2] = NETC_PHRASES;
    CHECK(!netc_get(bad, sizeof(bad), &port, &serial, &phrase));
    CHECK(!netc_get(NULL, 3, &port, &serial, &phrase));

    /* Copies, and the same message by the other path: shown once. */
    memset(&seen, 0, sizeof(seen));
    CHECK(netc_fresh(&seen, 1, 7, 0));
    CHECK(!netc_fresh(&seen, 1, 7, 100000));
    CHECK(!netc_fresh(&seen, 1, 7, 300000));
    CHECK(netc_fresh(&seen, 2, 7, 300000)); /* another player's */
    CHECK(netc_fresh(&seen, 1, 8, 2000000));
    CHECK(!netc_fresh(&seen, 1, 7, NETC_SEEN_US - 1));
    CHECK(netc_fresh(&seen, 1, 7, NETC_SEEN_US + 1)); /* long after: a restarted console's */
    CHECK(!netc_fresh(&seen, 4, 1, 0));
    for (unsigned k = 10; k < 10 + 2 * NETC_SEEN; k++)
        CHECK(netc_fresh(&seen, 3, k, 3000000 + k));
}

/* Who a joiner's frame waits for, and how a player who is out went
 * (net_who.h; tests/net_who.py plays whole sessions). */
static void who_waits(void)
{
    static const struct {
        int host_ok;
        unsigned in, late;
        const char *want;
    } c[] = {
        {0, 0x4, 0x4, "the host"},       /* the host isn't heard, whoever else is late */
        {1, 0x0, 0x0, "the host"},       /* two players: nobody else to wait for */
        {1, 0x0, 0x4, "the host"},       /* one who is out isn't waited for */
        {1, 0x4, 0x4, "player 3"},
        {1, 0xC, 0x8, "player 4"},
        {1, 0xC, 0xC, "players 3, 4"},
        {1, 0x5, 0x1, "player 1"},       /* the old host's port, after a takeover */
        {1, 0xC, 0x0, "another player"}, /* which one can't be told */
        {1, 0x4, 0x0, "another player"},
    };
    char who[32];

    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++) {
        netwho_waiting(who, sizeof(who), c[i].host_ok, c[i].in, c[i].late);
        if (strcmp(who, c[i].want) != 0)
            fprintf(stderr, "who_waits %u: \"%s\", not \"%s\"\n", (unsigned)i, who, c[i].want);
        CHECK(strcmp(who, c[i].want) == 0);
    }

    CHECK(!netwho_lost(40000, UINT64_MAX));             /* the game went on: left */
    CHECK(netwho_lost(20000000, UINT64_MAX));           /* it stood still for them, no direct path */
    CHECK(netwho_lost(20000000, 20000000));
    CHECK(!netwho_lost(20000000, 50000));               /* heard to the end: left after a long wait */
    CHECK(!netwho_lost(NETWHO_LOST_US - 1, UINT64_MAX));
    CHECK(strcmp(gdl_net_player_words(GDL_NET_LEFT), "left the game") == 0);
    CHECK(strcmp(gdl_net_player_words(GDL_NET_LOST), "lost the connection") == 0);
    CHECK(strcmp(gdl_net_player_words(GDL_NET_JOINED), "joined the game") == 0);
    CHECK(gdl_net_player_words(0) == NULL);
}

/* A T_CHAT is this protocol's packet, within the cap. */
static void chat_packet(void)
{
    NetBuf o, i;
    NetHeader h;
    unsigned char b[NETC_BYTES];

    memset(&o, 0, sizeof(o));
    netw_header(&o, T_CHAT, 1, 42);
    netc_put(b, 1, 9, 4);
    netw_pbytes(&o, b, sizeof(b));
    CHECK_EQ(o.n, NETW_HEADER + NETC_BYTES);
    CHECK(!o.full);
    CHECK_EQ(netw_parse(&i, o.b, o.n, &h), 1);
    CHECK_EQ(h.type, T_CHAT);
    CHECK_EQ(i.left, NETC_BYTES);
    CHECK(T_CHAT > T_SEATACK); /* the older types keep their numbers */
}

/* The live copy's packets (protocol 7): a full chunk fits through the
 * server, and the older types keep their numbers. */
static void copy_packets(void)
{
    NetBuf o;

    CHECK_EQ(T_CHAT, 28);
    CHECK_EQ(T_PAGEHASH, 29);
    CHECK_EQ(T_COPYDONE, 32);
    CHECK_EQ(T_KNOWS, 33);
    CHECK_EQ(NETW_BYE_REGROUP, 9);
    memset(&o, 0, sizeof(o));
    netw_header(&o, T_PAGES, 0, 42);
    o.lim = NETW_MAX - NETW_RELAY_PREFIX;
    for (int i = 0; i < NETW_COPY_HEAD + NETW_CHUNK; i++)
        netw_p8(&o, 0);
    CHECK(!o.full);
    CHECK_EQ(NETW_CHUNK % 8, 0); /* a chunk of page hashes holds whole hashes */
}

int main(void)
{
    sim();
    bars();
    ping_samples();
    lobby_packets();
    room_names();
    header_bytes();
    not_ours();
    proto1_answers();
    size_cap();
    quick_chat();
    who_waits();
    chat_packet();
    copy_packets();
    return check_result("xapi_net");
}
