/* A session's log of final frames (net_log.c): what goes in comes out, a
 * still player costs a byte a frame, events ride with their frame, and bad
 * bytes stop the reader. */
#include "../net_log.h"
#include "check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned rnd(unsigned *s)
{
    *s = *s * 1103515245u + 12345u;
    return *s >> 16;
}

static void random_pad(unsigned *s, GdlNetPad *p)
{
    memset(p, 0, sizeof(*p));
    p->buttons = (uint16_t)rnd(s);
    for (int k = 0; k < 8; k++)
        p->analog[k] = (uint8_t)rnd(s);
    p->lx = (int16_t)rnd(s);
    p->ly = (int16_t)-(int)(rnd(s) & 0x7FFF);
    p->rx = (int16_t)rnd(s);
    p->ry = (int16_t)rnd(s);
}

static int pad_eq(const GdlNetPad *a, const GdlNetPad *b)
{
    return a->buttons == b->buttons && !memcmp(a->analog, b->analog, 8) && a->lx == b->lx && a->ly == b->ly &&
           a->rx == b->rx && a->ry == b->ry;
}

#define FRAMES 5000

static GdlNetPad want[FRAMES][NETLOG_PORTS];
static uint8_t want_mask[FRAMES];

static void round_trip(void)
{
    NetLog l;
    NetLogReader r;
    NetLogFrame fr;
    unsigned s = 7;
    GdlNetPad cur[NETLOG_PORTS];
    uint32_t first = 3;
    int n = 0;

    memset(cur, 0, sizeof(cur));
    netlog_init(&l, first);
    for (int f = 0; f < FRAMES; f++) {
        uint8_t mask = (uint8_t)(f < 100 ? 1 : f < 3000 ? 0xF : 0xB);
        for (int i = 0; i < NETLOG_PORTS; i++)
            if (rnd(&s) % 40 == 0)
                random_pad(&s, &cur[i]);
        if (f == 1234) {
            CHECK(!netlog_event(&l, 7, "hello", 5)); /* START is the only event a log takes */
            CHECK(netlog_event(&l, NETLOG_EV_START, "hello", 5));
        }
        if (f == 1234)
            CHECK(!netlog_event(&l, NETLOG_EV_START, "x", 1)); /* one at a time */
        CHECK(netlog_add(&l, first + (uint32_t)f, mask, cur));
        want_mask[f] = mask;
        for (int i = 0; i < NETLOG_PORTS; i++) {
            memset(&want[f][i], 0, sizeof(want[f][i]));
            if (mask & (1u << i))
                want[f][i] = cur[i];
        }
    }
    CHECK(!netlog_add(&l, first + FRAMES + 1, 1, cur)); /* not the next frame */
    CHECK_EQ(l.next, first + FRAMES);

    netlog_reader(&r, l.b, l.n, l.first);
    while (netlog_next(&r, &fr)) {
        CHECK_EQ(fr.frame, first + (uint32_t)n);
        CHECK_EQ(fr.mask, want_mask[n]);
        for (int i = 0; i < NETLOG_PORTS; i++)
            CHECK(pad_eq(&fr.pad[i], &want[n][i]));
        if (n == 1234) {
            CHECK_EQ(fr.ev_type, NETLOG_EV_START);
            CHECK_EQ(fr.ev_len, 5);
            CHECK(fr.ev && !memcmp(fr.ev, "hello", 5));
        } else {
            CHECK_EQ(fr.ev_type, 0);
        }
        n++;
    }
    CHECK(!r.bad);
    CHECK_EQ(n, FRAMES);

    /* Through a file. */
    {
        size_t bn = 0;
        uint32_t bf = 0;
        unsigned char *b;
        CHECK(netlog_write_file(&l, "test_net_log.bin"));
        b = netlog_read_file("test_net_log.bin", &bn, &bf);
        CHECK(b != NULL);
        CHECK_EQ(bn, l.n);
        CHECK_EQ(bf, first);
        CHECK(b && !memcmp(b, l.b, l.n));
        free(b);
        remove("test_net_log.bin");
    }

    /* Cut anywhere: the reader stops, never reads past the end. */
    for (size_t cut = 0; cut < 400 && cut < l.n; cut++) {
        int frames = 0;
        netlog_reader(&r, l.b, cut, l.first);
        while (netlog_next(&r, &fr))
            frames++;
        CHECK(frames <= FRAMES);
    }
    /* A lead byte with unknown bits is bad. */
    {
        unsigned char b[2] = {0x41, 0};
        netlog_reader(&r, b, sizeof(b), 0);
        CHECK(!netlog_next(&r, &fr));
        CHECK(r.bad);
    }
    netlog_free(&l);
}

static void still_players_are_cheap(void)
{
    NetLog l;
    GdlNetPad cur[NETLOG_PORTS];

    memset(cur, 0, sizeof(cur));
    cur[0].buttons = 0x1000;
    cur[2].lx = 32767;
    netlog_init(&l, 0);
    for (uint32_t f = 0; f < 1000; f++)
        CHECK(netlog_add(&l, f, 0xF, cur));
    /* The first frame carries two pads, every other frame one byte. */
    CHECK_EQ(l.n, 1 + 1 + 2 * 18 + 999);
    netlog_free(&l);
}

static void dropped_player_is_zero(void)
{
    NetLog l;
    NetLogReader r;
    NetLogFrame fr;
    GdlNetPad cur[NETLOG_PORTS];

    memset(cur, 0, sizeof(cur));
    cur[1].buttons = 0x20;
    netlog_init(&l, 10);
    CHECK(netlog_add(&l, 10, 0x3, cur));
    CHECK(netlog_add(&l, 11, 0x1, cur)); /* player 2 gone: its pad is zeros */
    CHECK(netlog_add(&l, 12, 0x3, cur)); /* back with the same buttons: logged again */
    netlog_reader(&r, l.b, l.n, l.first);
    CHECK(netlog_next(&r, &fr) && fr.pad[1].buttons == 0x20);
    CHECK(netlog_next(&r, &fr) && fr.pad[1].buttons == 0 && fr.mask == 1);
    CHECK(netlog_next(&r, &fr) && fr.pad[1].buttons == 0x20 && fr.frame == 12);
    CHECK(!netlog_next(&r, &fr) && !r.bad);
    netlog_free(&l);
}

int main(void)
{
    round_trip();
    still_players_are_cheap();
    dropped_player_is_zero();
    return check_result("xapi_net_log");
}
