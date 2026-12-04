/* GDL_LOAD_STATS: where boot and level-load time goes (docs/load-speed.md).
 *
 * Off unless GDL_LOAD_STATS is set (1, or the frame time in ms over which a
 * frame counts as loading; 50 by default). Timed regions on the game's own
 * thread add to per-kind totals; a run of long frames is printed as one
 * load, split by kind, with "other" the rest of its wall time (the game's
 * own setup). Boot steps print as they finish. */
#ifndef GDL_LOADSTATS_H
#define GDL_LOADSTATS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    GDL_LS_OPEN,  /* opening a game file (path lookup included) */
    GDL_LS_KEPT,  /* of those, a disc file the game had closed, still open */
    GDL_LS_READ,  /* reading one */
    GDL_LS_SEEK,  /* seeking, and sizes */
    GDL_LS_CLOSE, /* closing one */
    GDL_LS_LIST,  /* a folder listed (a disc folder once; a name in another case) */
    GDL_LS_TEX,   /* textures decoded and uploaded */
    GDL_LS_DECODE, /* of that, decoding them to RGBA8 */
    GDL_LS_PROG,  /* GL programs generated, compiled and linked */
    GDL_LS_KINDS
};

/* 1 when on; reads GDL_LOAD_STATS on the first call. */
int gdl_ls_on(void);
/* A region's start (0 when off, or not on the game's thread). */
uint64_t gdl_ls_t0(void);
/* A region of `kind` that started at t0 (from gdl_ls_t0), and its bytes. */
void gdl_ls_add(int kind, uint64_t t0, uint64_t bytes);
/* A boot step done: its own time since t0 and the time since start. */
void gdl_ls_step(const char *what, uint64_t t0);
/* After every frame (gdl_platform_end_frame). */
void gdl_ls_frame(uint64_t frame);

#ifdef __cplusplus
}
#endif

#endif
