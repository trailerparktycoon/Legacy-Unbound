/* net: LAN play's packets (net_wire.c). Protocol 2's header as bytes and
 * read back, other protocols and stray datagrams told apart, the answer an
 * old build gets, and every packet within the 1,200-byte cap. */
#include "../net_wire.h"

#include <string.h>

#include "check.h"

static void header_bytes(void)
{
    NetBuf o, i;
    NetHeader h;
    static const unsigned char want[NETW_HEADER] = {'G', 'D', 'L', 'N', 2, T_MERGED, 3,
                                                    0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01};

    memset(&o, 0, sizeof(o));
    netw_header(&o, T_MERGED, 3, 0x0102030405060708ull);
    CHECK_EQ(o.n, NETW_HEADER);
    CHECK(memcmp(o.b, want, sizeof(want)) == 0);
    netw_p32(&o, 0xDEADBEEFu);
    CHECK_EQ(netw_parse(&i, o.b, o.n, &h), 1);
    CHECK_EQ(h.proto, 2);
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
    unsigned char p3[20] = {'G', 'D', 'L', 'N', 3, T_FIND};
    unsigned char junk[20] = {'X', 'D', 'L', 'N', 2, T_FIND};
    unsigned char shortp[14] = {'G', 'D', 'L', 'N', 2, T_FIND};

    /* Protocol 1 (the 32-bit session, no peer) and a newer one: -1, with
     * the protocol and type to answer by. */
    CHECK_EQ(netw_parse(&i, p1, sizeof(p1), &h), -1);
    CHECK_EQ(h.proto, 1);
    CHECK_EQ(h.type, T_HELLO);
    CHECK_EQ(netw_parse(&i, p3, sizeof(p3), &h), -1);
    CHECK_EQ(h.proto, 3);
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

int main(void)
{
    header_bytes();
    not_ours();
    proto1_answers();
    size_cap();
    return check_result("xapi_net");
}
