/* LAN netplay's packets (net.c, docs/netplay.md): the header every
 * datagram starts with, the byte writer and reader, and the sizes that
 * keep every datagram within NETW_MAX bytes. Plain C with no sockets, so
 * tests/test_net.c can check it on its own.
 *
 * PROTO 2's header, 15 bytes:
 *
 *   "GDLN" | proto (2) | type | peer | session key (64 bits, little end)
 *
 * peer is the sender's player port: 0 for the host, 1-3 for a joiner once
 * the host let it in, NETW_NO_PEER before. The session key is the host's
 * random number, given to a joiner in the welcome; a packet with another
 * key is dropped without a word. The first six bytes ("GDLN", proto, type)
 * stay where they are in every protocol, so a console can always tell an
 * older or newer one apart and say why it can't play with it. */
#ifndef GDL_NET_WIRE_H
#define GDL_NET_WIRE_H

#include "gdl_net.h"

#include <stddef.h>
#include <stdint.h>

#define NETW_PROTO 2
#define NETW_MAX 1200    /* bytes a datagram may have: fits any path's MTU, tunnels and all */
#define NETW_HEADER 15   /* "GDLN", proto, type, peer, key */
#define NETW_PAD_BYTES 18
#define NETW_PORTS 4
#define NETW_NO_PEER 0xFF
#define NETW_CHUNK 1000  /* save bytes per T_BLOB */
/* Online, every game packet goes through the server behind a 4-byte
 * prefix ('R', room handle, peer; server/proto.go), so it may have
 * NETW_MAX - NETW_RELAY_PREFIX bytes and the datagram stays within
 * NETW_MAX. */
#define NETW_RELAY_PREFIX 4

/* The types. Their numbers are as in protocol 1. */
enum {
    T_FIND = 1, T_HERE, T_HELLO, T_WELCOME, T_REJECT, T_BLOB, T_BLOBACK, T_START, T_INPUT, T_MERGED, T_BYE,
    /* Online, straight between two consoles (not through the server): a
     * try at a direct path, and its answer (docs/online.md). */
    T_PUNCH, T_PUNCH_ACK,
    /* In the lobby, the host to each joiner and back: a sequence number
     * and the host's clock (echoed), the round trip the host has for it
     * (ms, 0xFFFF unknown) and the delay it would pick now; for the delay
     * in T_START. */
    T_PING, T_PONG
};
#define NETW_PING_BYTES (4 + 8 + 2 + 1)
/* T_REJECT's reasons. */
enum { NETW_REJECT_BUILD = 1, NETW_REJECT_FULL = 2, NETW_REJECT_PROTO = 3 };
/* T_BYE's reasons. */
enum { NETW_BYE_LEFT = 1, NETW_BYE_HOST_ENDED, NETW_BYE_DESYNC, NETW_BYE_DROPPED, NETW_BYE_CANCEL };

/* What comes after the header, at most. */
/* ack, desync frame, lead, raise delay, raise frame (from first, signed),
 * first, count */
#define NETW_MERGED_HEAD (4 + 4 + 1 + 1 + 2 + 4 + 1)
#define NETW_MERGED_FRAME(players) (1 + (players) * NETW_PAD_BYTES)
#define NETW_INPUT_HEAD (4 + 4 + 8 + 4 + 1)   /* ack, hash frame, hash, first, count */
#define NETW_BLOB_HEAD (4 + 2 + 2 + 2)        /* total, chunk, chunks, length */
#define NETW_HELLO_BUILD 127                  /* the build string's bytes at most */

typedef struct NetBuf {
    unsigned char b[NETW_MAX];
    size_t n;    /* written so far */
    int full;    /* a write didn't fit: the packet must not go out */
    size_t lim;  /* bytes allowed, at most NETW_MAX (netw_header sets NETW_MAX) */
    const unsigned char *r;
    size_t left; /* still to read */
    int bad;     /* a read ran past the end */
} NetBuf;

typedef struct NetHeader {
    unsigned proto, type, peer;
    uint64_t key;
} NetHeader;

void netw_p8(NetBuf *o, unsigned v);
void netw_p16(NetBuf *o, unsigned v);
void netw_p32(NetBuf *o, uint32_t v);
void netw_p64(NetBuf *o, uint64_t v);
void netw_pbytes(NetBuf *o, const void *p, size_t n);
unsigned netw_g8(NetBuf *i);
unsigned netw_g16(NetBuf *i);
uint32_t netw_g32(NetBuf *i);
uint64_t netw_g64(NetBuf *i);
void netw_ppad(NetBuf *o, const GdlNetPad *p);
void netw_gpad(NetBuf *i, GdlNetPad *p);

/* Starts a packet: the header. */
void netw_header(NetBuf *o, unsigned type, unsigned peer, uint64_t key);
/* Reads a received datagram's header into *h and leaves *i at what
 * follows. 1 for this protocol's packet; 0 for none of ours (too short,
 * not "GDLN"); -1 for another protocol's, with h->proto and h->type set
 * (the rest is that protocol's). */
int netw_parse(NetBuf *i, const void *data, size_t n, NetHeader *h);
/* The host's answer to a protocol 1 joiner, in protocol 1, so the console
 * with the old build says why it can't join: to its T_FIND a T_HERE (so it
 * says hello), to its T_HELLO a T_REJECT, which it shows as "the host has
 * another build". Its length; 0 for any other type. */
size_t netw_proto1_answer(unsigned char *out, size_t cap, unsigned type);

/* Bytes still free in a packet being written. */
size_t netw_room(const NetBuf *o);

#endif
