/* Several whole consoles in one process, for test_net_frames.c: each is
 * net_console.c compiled with its own number, so each has net.c's statics to
 * itself, and the test is the network between them, their clock and their
 * players' hands. */
#ifndef GDL_XAPI_NET_CONSOLES_H
#define GDL_XAPI_NET_CONSOLES_H

#include "gdl_net.h"

#include <stddef.h>
#include <stdint.h>

#define CONSOLES 4
#define WORLD_SERVER 9 /* online: the server, where a relayed packet goes */

/* How a session starts on one console, as its lobby leaves it. */
typedef struct NetOpen {
    unsigned players;     /* the ports in, a mask */
    unsigned delay;
    int window;           /* rollback's; 0 lockstep */
    unsigned raise_max;   /* the host: how far the delay may go */
    int mesh;             /* 1: the joiners know each other's addresses */
    int relayed;          /* 1: online, every link through the server */
    int best_host;        /* the room's Best connection hosts: 1 on, held 30 s; more: that many seconds */
    int hashes;           /* 1: state hashes (world_hash) */
    unsigned timeout_s;
} NetOpen;

/* What the test looks at inside a console. */
typedef struct NetLook {
    int host;             /* 1: this console is the host */
    unsigned host_port, term, delay, raise_to;
    uint32_t raise_frame, desync_frame;
    unsigned checks, resyncs; /* the host: hashes that matched, resyncs that worked */
    int mesh_ms[4];       /* its round trip to each other joiner */
    char end[80];         /* why its session ended */
    char next[80];        /* and where it goes: "" the start screen */
} NetLook;

enum { NET_RAN, NET_WAITS, NET_OVER };
typedef struct NetConsole {
    void (*open)(const NetOpen *o);
    /* gdl_net_frame for frame n: NET_RAN once it went on; NET_WAITS while
     * it holds or waits (call again a little later: the frame's pad is read
     * once, as when rollback runs a frame again); NET_OVER when the session
     * ended here. */
    int (*frame)(uint32_t n);
    int (*wait_final)(uint32_t f); /* rollback's barrier, the same answers */
    void (*run_ahead)(int frames); /* what rollback.c sets at a frame's end */
    void (*waited)(uint32_t n, uint64_t us); /* the host: frame n waited this long for pads */
    void (*look)(NetLook *l);
    uint32_t (*final_through)(void);
    int (*final_pad)(uint32_t f, int port, GdlNetPad *st);
    int (*own_pad)(uint32_t f, GdlNetPad *st);
    int (*connected)(int port);
    void (*state)(int port, GdlNetPad *st);
    void (*movie_begin)(void);
    void (*movie_done)(void);
    int (*movie_all_done)(void);
    void (*movie_end)(void);
    int (*resync_wanted)(uint32_t *from);
    void (*resynced)(int ok);
} NetConsole;
extern const NetConsole net_console_c0, net_console_c1, net_console_c2, net_console_c3;

/* The test's side. */
extern uint64_t world_us;
extern int world_moves[CONSOLES]; /* how often each console's address changed */
void world_send(int from, int to, const void *data, size_t n);
int world_ready(int me);
int world_recv(int me, void *buf, size_t cap, int *from);
void world_pad(int me, uint32_t frame, GdlNetPad *p);
uint64_t world_hash(int me, uint32_t frame);

#endif
