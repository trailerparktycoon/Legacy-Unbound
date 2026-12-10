/* Quick chat in a netplay session (docs/netplay.md, "Quick chat"): five
 * fixed phrases a player sends with a button combo or a key, shown for a
 * few seconds on every console. Plain C with no sockets, so
 * tests/test_net.c checks it on its own; net.c sends and receives.
 *
 * A message is T_CHAT (net_wire.h) with NETC_BYTES after the header: the
 * game port of the player who said it, that player's serial for it, and
 * the phrase (0 to NETC_PHRASES - 1). Never free text. It goes outside the
 * game: no pad, frame, hash or saved state carries it, and a console that
 * misses one plays on the same.
 *
 * The sender sends each message NETC_COPIES times, NETC_COPY_US apart, to
 * the host and to every other joiner it has a direct path to (the mesh);
 * the host passes each copy it hears on to every joiner but the sender.
 * A console shows a message once: copies and the second path's are
 * dropped by the (port, serial) pair for NETC_SEEN_US. */
#ifndef GDL_NET_CHAT_H
#define GDL_NET_CHAT_H

#include "gdl_net.h"

#include <stddef.h>
#include <stdint.h>

#define NETC_PHRASES 5
#define NETC_BYTES 3
#define NETC_COPIES 3
#define NETC_COPY_US 100000u
/* A player says one thing at most this often. */
#define NETC_GAP_US 1500000u
#define NETC_SEEN_US 5000000u
#define NETC_PORTS 4
#define NETC_SEEN 8

/* "Need food!", "Over here", "Wait for me", "Ready", "Good game"; NULL out
 * of range. */
const char *netc_phrase(int phrase);

/* The pad's combos, on this console's own pad before it goes into a frame
 * (net.c's local_pad), and the keyboard's keys:
 *
 *   Back + D-pad up, right, down, left   phrases 0, 1, 2, 3
 *   Back + Y (the top face button)       phrase 4
 *   F1 to F5                             phrases 0 to 4
 *
 * While Back is held the D-pad and Y are taken out of the pad, and a
 * button that made a combo stays out until it is let go (Back let go
 * first), so the game never sees the press. Back itself goes through as
 * always. keys: bit i set while F(i+1) is down. Returns the phrase a new
 * press asks for, or -1. */
typedef struct NetcInput {
    unsigned held;  /* combo buttons down at the last call (NETC_IN_*) */
    unsigned swallow; /* taken out of the pad until let go */
    unsigned keys;  /* F keys down at the last call */
} NetcInput;
enum { NETC_IN_UP = 1, NETC_IN_RIGHT = 2, NETC_IN_DOWN = 4, NETC_IN_LEFT = 8, NETC_IN_Y = 16 };
int netc_input(NetcInput *s, GdlNetPad *p, unsigned keys);

/* The rate limit: 1 when a message may go now (and counts it), 0 too soon
 * after the last. */
typedef struct NetcRate {
    uint64_t last_us;
    int any;
} NetcRate;
int netc_rate_ok(NetcRate *r, uint64_t now_us);

/* T_CHAT's bytes after the header, and back: 0 for a packet too short or
 * out of range (port, phrase), which is dropped. */
void netc_put(unsigned char out[NETC_BYTES], int port, unsigned serial, int phrase);
int netc_get(const unsigned char *b, size_t n, int *port, unsigned *serial, int *phrase);

/* 1 when (port, serial) wasn't seen in the last NETC_SEEN_US (and notes
 * it), 0 for a copy. */
typedef struct NetcSeen {
    unsigned serial[NETC_PORTS][NETC_SEEN];
    uint64_t at[NETC_PORTS][NETC_SEEN];
    int next[NETC_PORTS];
} NetcSeen;
int netc_fresh(NetcSeen *s, int port, unsigned serial, uint64_t now_us);

#endif
