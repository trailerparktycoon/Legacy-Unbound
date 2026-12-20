/* A netplay session's log of final frames (net_log.h). */
#include "net_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAD_BYTES 18 /* NETW_PAD_BYTES: buttons, 8 analog, 4 sticks */

static void pad_put(unsigned char *o, const GdlNetPad *p)
{
    o[0] = (unsigned char)p->buttons;
    o[1] = (unsigned char)(p->buttons >> 8);
    memcpy(o + 2, p->analog, 8);
    o[10] = (unsigned char)p->lx;
    o[11] = (unsigned char)((uint16_t)p->lx >> 8);
    o[12] = (unsigned char)p->ly;
    o[13] = (unsigned char)((uint16_t)p->ly >> 8);
    o[14] = (unsigned char)p->rx;
    o[15] = (unsigned char)((uint16_t)p->rx >> 8);
    o[16] = (unsigned char)p->ry;
    o[17] = (unsigned char)((uint16_t)p->ry >> 8);
}

static void pad_get(const unsigned char *in, GdlNetPad *p)
{
    memset(p, 0, sizeof(*p));
    p->buttons = (uint16_t)(in[0] | in[1] << 8);
    memcpy(p->analog, in + 2, 8);
    p->lx = (int16_t)(uint16_t)(in[10] | in[11] << 8);
    p->ly = (int16_t)(uint16_t)(in[12] | in[13] << 8);
    p->rx = (int16_t)(uint16_t)(in[14] | in[15] << 8);
    p->ry = (int16_t)(uint16_t)(in[16] | in[17] << 8);
}

/* Pads compare by their bytes in the log, so padding in the struct never
 * counts. */
static int pad_same(const GdlNetPad *a, const GdlNetPad *b)
{
    unsigned char x[PAD_BYTES], y[PAD_BYTES];
    pad_put(x, a);
    pad_put(y, b);
    return memcmp(x, y, PAD_BYTES) == 0;
}

void netlog_init(NetLog *l, uint32_t first)
{
    memset(l, 0, sizeof(*l));
    l->first = l->next = first;
}

void netlog_free(NetLog *l)
{
    free(l->b);
    netlog_init(l, 0);
}

static int room(NetLog *l, size_t more)
{
    size_t cap;
    unsigned char *b;

    if (l->n + more <= l->cap)
        return 1;
    if (l->n + more > NETLOG_MAX_BYTES)
        return 0;
    cap = l->cap ? l->cap * 2 : 64u << 10;
    while (cap < l->n + more)
        cap *= 2;
    if (cap > NETLOG_MAX_BYTES)
        cap = NETLOG_MAX_BYTES;
    b = (unsigned char *)realloc(l->b, cap);
    if (!b)
        return 0;
    l->b = b;
    l->cap = cap;
    return 1;
}

int netlog_event(NetLog *l, unsigned type, const void *data, unsigned len)
{
    /* START is the only event a log holds, and its text the only thing in
     * a log but pads: logs go into desync reports (docs/netplay.md, "A
     * desync report"), which must carry nothing about the players. */
    if (l->ev_on || type != NETLOG_EV_START || len > NETLOG_MAX_EVENT)
        return 0;
    l->ev_type = (unsigned char)type;
    l->ev_len = (uint16_t)len;
    if (len)
        memcpy(l->ev, data, len);
    l->ev_on = 1;
    return 1;
}

int netlog_add(NetLog *l, uint32_t f, uint8_t mask, const GdlNetPad *pad)
{
    unsigned changed = 0, nchanged = 0;
    size_t need;
    unsigned char *o;

    if (l->full || f != l->next)
        return 0;
    for (int i = 0; i < NETLOG_PORTS; i++) {
        /* An absent port's pad is all zeros to the game (gdl_net_port_state). */
        GdlNetPad z;
        const GdlNetPad *p = pad + i;
        if (!(mask & (1u << i))) {
            memset(&z, 0, sizeof(z));
            p = &z;
        }
        if (!pad_same(p, &l->last[i])) {
            changed |= 1u << i;
            nchanged++;
        }
    }
    need = 1 + (changed ? 1 + nchanged * PAD_BYTES : 0) + (l->ev_on ? 3u + l->ev_len : 0);
    if (!room(l, need)) {
        l->full = 1;
        return 0;
    }
    o = l->b + l->n;
    *o++ = (unsigned char)((mask & 0xF) | (changed ? 0x10 : 0) | (l->ev_on ? 0x20 : 0));
    if (changed) {
        *o++ = (unsigned char)changed;
        for (int i = 0; i < NETLOG_PORTS; i++)
            if (changed & (1u << i)) {
                if (mask & (1u << i))
                    l->last[i] = pad[i];
                else
                    memset(&l->last[i], 0, sizeof(l->last[i]));
                pad_put(o, &l->last[i]);
                o += PAD_BYTES;
            }
    }
    if (l->ev_on) {
        *o++ = l->ev_type;
        *o++ = (unsigned char)l->ev_len;
        *o++ = (unsigned char)(l->ev_len >> 8);
        memcpy(o, l->ev, l->ev_len);
        o += l->ev_len;
        l->ev_on = 0;
    }
    l->n = (size_t)(o - l->b);
    l->next = f + 1;
    return 1;
}

void netlog_reader(NetLogReader *r, const unsigned char *b, size_t n, uint32_t first)
{
    memset(r, 0, sizeof(*r));
    r->b = b;
    r->n = n;
    r->frame = first;
}

int netlog_next(NetLogReader *r, NetLogFrame *out)
{
    unsigned lead;

    if (r->bad || r->at >= r->n)
        return 0;
    memset(out, 0, sizeof(*out));
    lead = r->b[r->at++];
    if (lead & 0xC0) {
        r->bad = 1;
        return 0;
    }
    if (lead & 0x10) {
        unsigned changed;
        if (r->at >= r->n) {
            r->bad = 1;
            return 0;
        }
        changed = r->b[r->at++];
        if (!changed || changed > 0xF) {
            r->bad = 1;
            return 0;
        }
        for (int i = 0; i < NETLOG_PORTS; i++)
            if (changed & (1u << i)) {
                if (r->at + PAD_BYTES > r->n) {
                    r->bad = 1;
                    return 0;
                }
                pad_get(r->b + r->at, &r->last[i]);
                r->at += PAD_BYTES;
            }
    }
    if (lead & 0x20) {
        unsigned len;
        if (r->at + 3 > r->n) {
            r->bad = 1;
            return 0;
        }
        out->ev_type = r->b[r->at];
        len = r->b[r->at + 1] | (unsigned)r->b[r->at + 2] << 8;
        r->at += 3;
        if (!out->ev_type || len > NETLOG_MAX_EVENT || r->at + len > r->n) {
            r->bad = 1;
            return 0;
        }
        out->ev_len = (uint16_t)len;
        out->ev = r->b + r->at;
        r->at += len;
    }
    out->frame = r->frame++;
    out->mask = (uint8_t)(lead & 0xF);
    for (int i = 0; i < NETLOG_PORTS; i++)
        if (out->mask & (1u << i))
            out->pad[i] = r->last[i];
    return 1;
}

static void file_header(const NetLog *l, unsigned char h[12])
{
    static const unsigned char magic[8] = {'G', 'D', 'L', 'L', 1, 0, 0, 0};
    memcpy(h, magic, 8);
    h[8] = (unsigned char)l->first;
    h[9] = (unsigned char)(l->first >> 8);
    h[10] = (unsigned char)(l->first >> 16);
    h[11] = (unsigned char)(l->first >> 24);
}

int netlog_write_file(const NetLog *l, const char *path)
{
    unsigned char h[12];
    FILE *f = fopen(path, "wb");
    int ok;

    if (!f)
        return 0;
    file_header(l, h);
    ok = fwrite(h, 1, sizeof(h), f) == sizeof(h) && (l->n == 0 || fwrite(l->b, 1, l->n, f) == l->n);
    return fclose(f) == 0 && ok;
}

unsigned char *netlog_file_bytes(const NetLog *l, size_t *n)
{
    unsigned char *b = (unsigned char *)malloc(12 + l->n);
    if (!b)
        return NULL;
    file_header(l, b);
    if (l->n)
        memcpy(b + 12, l->b, l->n);
    *n = 12 + l->n;
    return b;
}

unsigned char *netlog_read_file(const char *path, size_t *n, uint32_t *first)
{
    unsigned char h[12], *b = NULL;
    FILE *f = fopen(path, "rb");
    long size;

    if (!f)
        return NULL;
    if (fread(h, 1, sizeof(h), f) != sizeof(h) || memcmp(h, "GDLL", 4) != 0 || h[4] != 1 ||
        fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < (long)sizeof(h) ||
        (size_t)size - sizeof(h) > NETLOG_MAX_BYTES || fseek(f, (long)sizeof(h), SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    *n = (size_t)size - sizeof(h);
    *first = h[8] | (uint32_t)h[9] << 8 | (uint32_t)h[10] << 16 | (uint32_t)h[11] << 24;
    b = (unsigned char *)malloc(*n ? *n : 1);
    if (b && *n && fread(b, 1, *n, f) != *n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    return b;
}
