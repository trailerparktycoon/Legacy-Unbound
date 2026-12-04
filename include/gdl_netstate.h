/* Whole-game snapshots for rollback (src/game/netstate.c, docs/netstate.md). */
#ifndef GDL_NETSTATE_H
#define GDL_NETSTATE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    GDL_NET_REGION_DATA = 1, /* the game's .data */
    GDL_NET_REGION_BSS,      /* the game's .bss */
    GDL_NET_REGION_POOL,     /* the used bottom of the game's memory pool */
    GDL_NET_REGION_POOL_HI,  /* AllocHiMem's part at the pool's top */
    GDL_NET_REGION_HOST,     /* a host heap block the game writes in play (gdl_netstate_host_block) */
};
#define GDL_NET_MAX_REGIONS 80

typedef struct {
    int kind;
    void *addr;
    size_t len;
} GdlNetRegion;

/* The regions a snapshot covers now; 0 when the build has no game data
 * sections. */
int gdl_netstate_regions(GdlNetRegion *r, int max);
/* Bytes a snapshot needs now. */
size_t gdl_netstate_size(void);
/* Copies the state into buf; returns its length, 0 when it doesn't fit. */
size_t gdl_netstate_save(void *buf, size_t cap);
/* Puts a snapshot from this process back; 0 on success. */
int gdl_netstate_restore(const void *buf, size_t len);

/* Puts a snapshot from another run of the same build back, moving the
 * pointers into the image and the pool; 0 on success. */
int gdl_netstate_load(const void *buf, size_t len);

/* Dirty-page snapshots (docs/netstate.md, "Saving only the pages the game
 * writes"): a ring of GDL_NET_RING slots, each holding only the pages the
 * game has written since a base copy taken at the start of a level, plus
 * the platform part. A slot can be restored while the level lasts and no
 * model is set up; restores return GDL_NET_REFUSED otherwise. */
#define GDL_NET_RING 16
#define GDL_NET_REFUSED (-2)
enum {
    GDL_NET_MEMORY_ONLY = 1, /* drestore: leave the platform part (files, timers, pads, clock) alone */
    GDL_NET_NO_CHECK = 2,    /* dsave: no cold pages checked (a rollback's replayed frames but the
                                last; the next checked save drops the slot if it missed a page) */
};
int gdl_netstate_dsave(int slot, int flags);
int gdl_netstate_drestore(int slot, int flags);
uint64_t gdl_netstate_dslot_frame(int slot); /* the frame a slot holds, 0 for none */
void gdl_netstate_ddrop(int slot);           /* forget a slot */
unsigned long long gdl_netstate_ddropped(void); /* slots a newly hot page has dropped, ever */
/* How many pages are tracked and how many of them the game writes. */
void gdl_netstate_dpages(unsigned *hot, unsigned *tracked);

/* Hooks: the main loop's marks (src/game/patches.txt) and the frame end
 * (entry.c). */
void gdl_netstate_init(void); /* reads the settings; entry.c, at the start */
void gdl_netstate_mark(int where);
void gdl_netstate_frame(uint64_t frame);

#ifdef __cplusplus
}
#endif

#endif
