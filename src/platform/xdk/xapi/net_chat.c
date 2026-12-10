/* Quick chat's phrases, combos, rate limit, bytes and copies (net_chat.h). */
#include "net_chat.h"

#include <string.h>

#define PAD_UP 0x0001u
#define PAD_DOWN 0x0002u
#define PAD_LEFT 0x0004u
#define PAD_RIGHT 0x0008u
#define PAD_BACK 0x0020u
#define ANALOG_Y 3
#define ANALOG_DOWN 0x20 /* the game's own "pressed" (gcontrolpads.cpp) */

static const char *const phrases[NETC_PHRASES] = {"Need food!", "Over here", "Wait for me", "Ready", "Good game"};

const char *netc_phrase(int phrase)
{
    return phrase >= 0 && phrase < NETC_PHRASES ? phrases[phrase] : NULL;
}

/* The combo buttons down on the pad (NETC_IN_*). */
static unsigned combo_down(const GdlNetPad *p)
{
    unsigned d = 0;

    if (p->buttons & PAD_UP)
        d |= NETC_IN_UP;
    if (p->buttons & PAD_RIGHT)
        d |= NETC_IN_RIGHT;
    if (p->buttons & PAD_DOWN)
        d |= NETC_IN_DOWN;
    if (p->buttons & PAD_LEFT)
        d |= NETC_IN_LEFT;
    if (p->analog[ANALOG_Y] >= ANALOG_DOWN)
        d |= NETC_IN_Y;
    return d;
}

static void take_out(GdlNetPad *p, unsigned which)
{
    if (which & NETC_IN_UP)
        p->buttons &= (uint16_t)~PAD_UP;
    if (which & NETC_IN_RIGHT)
        p->buttons &= (uint16_t)~PAD_RIGHT;
    if (which & NETC_IN_DOWN)
        p->buttons &= (uint16_t)~PAD_DOWN;
    if (which & NETC_IN_LEFT)
        p->buttons &= (uint16_t)~PAD_LEFT;
    if (which & NETC_IN_Y)
        p->analog[ANALOG_Y] = 0;
}

int netc_input(NetcInput *s, GdlNetPad *p, unsigned keys)
{
    unsigned down = combo_down(p), fresh = down & ~s->held;
    int back = (p->buttons & PAD_BACK) != 0, phrase = -1;
    unsigned kfresh = keys & ~s->keys & 0x1Fu;

    s->held = down;
    s->keys = keys;
    /* A button that made a combo stays out until it is let go. */
    s->swallow &= down;
    if (back) {
        static const unsigned order[NETC_PHRASES] = {NETC_IN_UP, NETC_IN_RIGHT, NETC_IN_DOWN, NETC_IN_LEFT,
                                                     NETC_IN_Y};
        for (int i = 0; i < NETC_PHRASES; i++)
            if (fresh & order[i]) {
                phrase = i;
                break;
            }
        s->swallow |= down;
    }
    take_out(p, s->swallow);
    if (phrase < 0)
        for (int i = 0; i < NETC_PHRASES; i++)
            if (kfresh & (1u << i)) {
                phrase = i;
                break;
            }
    return phrase;
}

int netc_rate_ok(NetcRate *r, uint64_t now_us)
{
    if (r->any && now_us - r->last_us < NETC_GAP_US)
        return 0;
    r->any = 1;
    r->last_us = now_us;
    return 1;
}

void netc_put(unsigned char out[NETC_BYTES], int port, unsigned serial, int phrase)
{
    out[0] = (unsigned char)port;
    out[1] = (unsigned char)serial;
    out[2] = (unsigned char)phrase;
}

int netc_get(const unsigned char *b, size_t n, int *port, unsigned *serial, int *phrase)
{
    if (!b || n < NETC_BYTES || b[0] >= NETC_PORTS || b[2] >= NETC_PHRASES)
        return 0;
    *port = b[0];
    *serial = b[1];
    *phrase = b[2];
    return 1;
}

int netc_fresh(NetcSeen *s, int port, unsigned serial, uint64_t now_us)
{
    int k;

    if (port < 0 || port >= NETC_PORTS)
        return 0;
    for (k = 0; k < NETC_SEEN; k++) {
        uint64_t at = s->at[port][k];
        if (at && now_us + 1 - at < NETC_SEEN_US && s->serial[port][k] == (serial & 0xFFu))
            return 0;
    }
    k = s->next[port];
    s->serial[port][k] = serial & 0xFFu;
    s->at[port][k] = now_us + 1;
    s->next[port] = (k + 1) % NETC_SEEN;
    return 1;
}
