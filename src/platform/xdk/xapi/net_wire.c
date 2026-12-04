/* LAN netplay's packets: header, writer and reader (net_wire.h). */
#include "net_wire.h"

#include <stdio.h>

#include <string.h>

/* Every packet net.c sends, at its largest, within NETW_MAX. */
typedef char netw_blob_fits[NETW_HEADER + NETW_BLOB_HEAD + NETW_CHUNK <= NETW_MAX ? 1 : -1];
typedef char netw_hello_fits[NETW_HEADER + 1 + NETW_HELLO_BUILD <= NETW_MAX ? 1 : -1];
typedef char netw_input_fits[NETW_HEADER + NETW_INPUT_HEAD + 16 * NETW_PAD_BYTES <= NETW_MAX ? 1 : -1];
/* Sixteen frames of four players' pads fit; net.c caps the window by bytes
 * as well, so a longer window would only send fewer frames at a time. */
typedef char netw_merged_fits[NETW_HEADER + NETW_MERGED_HEAD + 16 * NETW_MERGED_FRAME(NETW_PORTS) <= NETW_MAX ? 1
                                                                                                           : -1];

/* The bytes a packet may have: NETW_MAX, or less when it goes behind a
 * relay prefix (net.c sets lim then). */
static size_t netw_lim(const NetBuf *o)
{
    return o->lim && o->lim < sizeof(o->b) ? o->lim : sizeof(o->b);
}

void netw_p8(NetBuf *o, unsigned v)
{
    if (o->n < netw_lim(o))
        o->b[o->n++] = (unsigned char)v;
    else
        o->full = 1;
}

void netw_p16(NetBuf *o, unsigned v)
{
    netw_p8(o, v & 0xFF);
    netw_p8(o, (v >> 8) & 0xFF);
}

void netw_p32(NetBuf *o, uint32_t v)
{
    netw_p16(o, v & 0xFFFF);
    netw_p16(o, v >> 16);
}

void netw_p64(NetBuf *o, uint64_t v)
{
    netw_p32(o, (uint32_t)v);
    netw_p32(o, (uint32_t)(v >> 32));
}

void netw_pbytes(NetBuf *o, const void *p, size_t n)
{
    if (o->n + n <= netw_lim(o)) {
        memcpy(o->b + o->n, p, n);
        o->n += n;
    } else {
        o->full = 1;
    }
}

unsigned netw_g8(NetBuf *i)
{
    if (!i->left) {
        i->bad = 1;
        return 0;
    }
    i->left--;
    return *i->r++;
}

unsigned netw_g16(NetBuf *i)
{
    unsigned v = netw_g8(i);
    return v | netw_g8(i) << 8;
}

uint32_t netw_g32(NetBuf *i)
{
    uint32_t v = netw_g16(i);
    return v | (uint32_t)netw_g16(i) << 16;
}

uint64_t netw_g64(NetBuf *i)
{
    uint64_t v = netw_g32(i);
    return v | (uint64_t)netw_g32(i) << 32;
}

void netw_ppad(NetBuf *o, const GdlNetPad *p)
{
    netw_p16(o, p->buttons);
    netw_pbytes(o, p->analog, 8);
    netw_p16(o, (uint16_t)p->lx);
    netw_p16(o, (uint16_t)p->ly);
    netw_p16(o, (uint16_t)p->rx);
    netw_p16(o, (uint16_t)p->ry);
}

void netw_gpad(NetBuf *i, GdlNetPad *p)
{
    p->buttons = (uint16_t)netw_g16(i);
    for (int k = 0; k < 8; k++)
        p->analog[k] = (uint8_t)netw_g8(i);
    p->lx = (int16_t)netw_g16(i);
    p->ly = (int16_t)netw_g16(i);
    p->rx = (int16_t)netw_g16(i);
    p->ry = (int16_t)netw_g16(i);
}

void netw_header(NetBuf *o, unsigned type, unsigned peer, uint64_t key)
{
    o->n = 0;
    o->full = 0;
    o->lim = NETW_MAX;
    netw_pbytes(o, "GDLN", 4);
    netw_p8(o, NETW_PROTO);
    netw_p8(o, type);
    netw_p8(o, peer);
    netw_p64(o, key);
}

int netw_parse(NetBuf *i, const void *data, size_t n, NetHeader *h)
{
    const unsigned char *raw = (const unsigned char *)data;

    memset(h, 0, sizeof(*h));
    if (n < 6 || memcmp(raw, "GDLN", 4) != 0)
        return 0;
    h->proto = raw[4];
    h->type = raw[5];
    if (h->proto != NETW_PROTO)
        return -1;
    if (n < NETW_HEADER)
        return 0;
    i->r = raw;
    i->left = n;
    i->bad = 0;
    i->r += 6;
    i->left -= 6;
    h->peer = netw_g8(i);
    h->key = netw_g64(i);
    return 1;
}

size_t netw_proto1_answer(unsigned char *out, size_t cap, unsigned type)
{
    /* "GDLN" | 1 | type | session (32 bits, 0) | T_HERE: players, ports;
     * T_REJECT: reason 1 (another build). */
    unsigned char p[12] = {'G', 'D', 'L', 'N', 1, 0, 0, 0, 0, 0, 0, 0};
    size_t n;

    if (type == T_FIND) {
        p[5] = T_HERE;
        p[10] = 1;
        p[11] = NETW_PORTS;
        n = 12;
    } else if (type == T_HELLO) {
        p[5] = T_REJECT;
        p[10] = NETW_REJECT_BUILD;
        n = 11;
    } else {
        return 0;
    }
    if (cap < n)
        return 0;
    memcpy(out, p, n);
    return n;
}

size_t netw_room(const NetBuf *o)
{
    return o->n < netw_lim(o) ? netw_lim(o) - o->n : 0;
}

int netw_bars(int ping_ms, int loss_pct)
{
    int b;

    if (ping_ms < 0)
        return 0;
    b = ping_ms < 40 ? 4 : ping_ms < 80 ? 3 : ping_ms < 150 ? 2 : 1;
    if (loss_pct > 2 && b > 1)
        b--;
    return b;
}

uint32_t netw_ping_sample(uint64_t rtt_us, uint64_t held_us, int *clean)
{
    *clean = held_us < NETW_PING_CLEAN_US;
    if (held_us > NETW_PING_HELD_MAX_US)
        return UINT32_MAX;
    if (!*clean)
        rtt_us = held_us / 2 < rtt_us ? rtt_us - held_us / 2 : 0;
    return rtt_us > 0xFFFFFFFEu ? 0xFFFFFFFEu : (uint32_t)rtt_us;
}

/* A room's name for the public list: one word from each list and a number,
 * so no player ever types what strangers read. Both lists are plain and
 * harmless in any pairing. */
static const char *const name_a[NETW_NAME_WORDS] = {
    "Iron", "Silver", "Golden", "Ashen", "Amber", "Crimson", "Azure", "Emerald", "Frozen", "Burning", "Hidden",
    "Ancient", "Silent", "Stormy", "Misty", "Shadow", "Sunlit", "Moonlit", "Thorny", "Stone", "Copper", "Ivory",
    "Jade", "Brave", "Lucky", "Wild", "Hollow", "Dusky", "Bright", "Royal", "Rusty", "Mossy"};
static const char *const name_b[NETW_NAME_WORDS] = {
    "Keep", "Tower", "Vault", "Forge", "Crypt", "Grove", "Gate", "Hall", "Spire", "Cavern", "Bridge",
    "Harbor", "Citadel", "Temple", "Garden", "Mine", "Market", "Camp", "Ridge", "Valley", "Peak", "Marsh",
    "Dungeon", "Library", "Tavern", "Castle", "Fortress", "Watch", "Bastion", "Lantern", "Banner", "Shield"};

void netw_room_name(unsigned a, unsigned b, unsigned n, char *out, size_t cap)
{
    if (!cap)
        return;
    snprintf(out, cap, "%s %s %u", name_a[a % NETW_NAME_WORDS], name_b[b % NETW_NAME_WORDS], n % 99 + 1);
}
