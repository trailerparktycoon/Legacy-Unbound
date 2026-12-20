/* A netplay session's log (docs/netplay.md, "Catching up"): every final
 * frame from the session's first, as the players in it and their pads, so
 * a console that has no game yet (a friend arriving late) or the wrong one
 * (a desync) can build the session's game again by running the frames
 * itself. Only pads cross the network, and every console plays the same
 * game from the same pads, so the frames are all it needs: a memory image
 * couldn't go from one platform's build to another's.
 *
 * Plain C with no sockets, so tests/test_net_log.c checks it on its own.
 *
 * The bytes, a frame after another from `first`:
 *
 *   lead byte: the port mask (bits 0-3); bit 4: a pad changed, then a byte
 *   of the ports whose pads changed and NETW_PAD_BYTES for each (net_wire's
 *   pad layout); bit 5: an event, then its type byte, a 16-bit length and
 *   its bytes.
 *
 * A port's pad is compared with its last one in the log (all zeros at the
 * start), so a player standing still costs one byte a frame for everyone. */
#ifndef GDL_NET_LOG_H
#define GDL_NET_LOG_H

#include "gdl_net.h"

#include <stddef.h>
#include <stdint.h>

#define NETLOG_PORTS 4
/* Event types. START, at frame 0: the session's sim settings (a length
 * byte and the text), then its difficulty and multiplayer mode (a byte
 * each, 0xFF the game's own). */
#define NETLOG_EV_START 1
#define NETLOG_MAX_EVENT 4096
/* About 30 hours of four players pressing a button each frame; far past
 * any catch-up anyone would wait for. A log that would grow past it stops
 * taking frames (netlog_full). */
#define NETLOG_MAX_BYTES (64u << 20)

typedef struct NetLog {
    unsigned char *b;
    size_t n, cap;
    uint32_t first, next; /* the first frame, the one after the last */
    int full;
    GdlNetPad last[NETLOG_PORTS];
    /* An event waiting for the next frame. */
    unsigned char ev_type;
    uint16_t ev_len;
    unsigned char ev[NETLOG_MAX_EVENT];
    int ev_on;
} NetLog;

typedef struct NetLogFrame {
    uint32_t frame;
    uint8_t mask;
    GdlNetPad pad[NETLOG_PORTS];
    unsigned char ev_type; /* 0 none */
    uint16_t ev_len;
    const unsigned char *ev;
} NetLogFrame;

typedef struct NetLogReader {
    const unsigned char *b;
    size_t n, at;
    uint32_t frame;
    GdlNetPad last[NETLOG_PORTS];
    int bad;
} NetLogReader;

void netlog_init(NetLog *l, uint32_t first);
void netlog_free(NetLog *l);
/* Frame f's players and pads; f must be l->next. 0 when it isn't, or the
 * log is full. An event set before goes with it. */
int netlog_add(NetLog *l, uint32_t f, uint8_t mask, const GdlNetPad *pad);
/* An event for the next frame added (one at a time; 0 when one waits). */
int netlog_event(NetLog *l, unsigned type, const void *data, unsigned len);

void netlog_reader(NetLogReader *r, const unsigned char *b, size_t n, uint32_t first);
/* The next frame; 0 at the end or on bad bytes (r->bad). */
int netlog_next(NetLogReader *r, NetLogFrame *out);

/* Whole logs to and from a file (tests, GDL_NET_LOG_OUT): "GDLL", version,
 * first frame, then the bytes. */
int netlog_write_file(const NetLog *l, const char *path);
/* The same bytes in memory, malloc'd (a desync report's inputs). */
unsigned char *netlog_file_bytes(const NetLog *l, size_t *n);
unsigned char *netlog_read_file(const char *path, size_t *n, uint32_t *first);

#endif
