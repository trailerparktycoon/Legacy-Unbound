/* The main loop's marks (src/game/patches.txt, GauntletMain) for
 * netstate.c's bench. Here, in a library switch_stubs.py reads, so the game's
 * call to it gets no stub; netstate.c sets the hook when the bench is on. */
#include <stdlib.h>
void (*gdl_netstate_mark_hook)(int where);

void gdl_netstate_mark(int where)
{
    if (gdl_netstate_mark_hook)
        gdl_netstate_mark_hook(where);
}

/* The sound engine's block table in the game's pool (mempool.c's pool_init,
 * src/game/patches.txt): a hole in netstate.c's restores. */
void *gdl_sound_blocks;
int gdl_sound_blocks_len;

/* Rollback replays (netstate.c): while set, MBEndFrame leaves out the
 * model tree's traversal (src/game/patches.txt), the draw of a frame that
 * is never shown. */
int gdl_netstate_skip_draw_now;

int gdl_netstate_skip_draw(void)
{
    return gdl_netstate_skip_draw_now;
}

/* Node types whose draw a replayed frame's walk still runs, by bit
 * (pb_tree.h's MBNODE_TYPE). By default the particle systems' two:
 * PSYS_NODE (MBDrawPsysTest, whether the system is in view, and
 * MBTraversePsys, which lists it) and PSYS_DRAW_NODE (MBDrawPsysObjects,
 * which ages, spawns and retires the particles as it draws them). Only the
 * draw runs them, so a replay that left them out handed the next shown
 * frame systems some frames behind the game, and torches and other fires
 * dimmed and flickered for a few frames after each rollback. A replayed
 * frame draws nothing (d3d_device.c), and the walk keeps the game's seed
 * (patches.txt), so this changes no game state. GDL_NETSTATE_WALK_KEEP=mask
 * sets the mask instead (debugging; 0 for none). */
#define WALK_KEEP_DEFAULT ((1L << 9) | (1L << 14)) /* PSYS_DRAW_NODE, PSYS_NODE */

int gdl_netstate_walk_keeps(int type)
{
    static long keep = -1;
    if (keep < 0) {
        const char *e = getenv("GDL_NETSTATE_WALK_KEEP");
        keep = e ? strtol(e, NULL, 0) : WALK_KEEP_DEFAULT;
    }
    return type >= 0 && type < 31 && ((keep >> type) & 1);
}

/* Host heap blocks the game writes in play, for snapshots (netstate.c),
 * by id: 0-5 world.1b.c's host copies of a world's objects, item info and
 * world animations (src/game/patches.txt); 8 + 2 * model and the one after,
 * model_expand.c's host copies of a model's header and ROM objects. */
void *gdl_host_block_p[64];
size_t gdl_host_block_n[64];

void gdl_host_target_add(const void *p, size_t n); /* src/platform/xdk/xdk_mem.c */

void gdl_netstate_host_block(int id, void *p, size_t n)
{
    /* A live copy's host target too (docs/livecopy.md, "Host pointers"):
     * once the block is freed, pointers left into it stay each console's. */
    gdl_host_target_add(p, n);
    if (id >= 0 && id < 64) {
        gdl_host_block_p[id] = p;
        gdl_host_block_n[id] = p ? n : 0;
    }
}

/* Rollback (rollback.c): the main loop's top, where a misprediction found
 * inside a frame comes back to (src/game/patches.txt, GauntletMain), and
 * the barrier a load calls first (model_expand.c's SetupModel). Here, in a
 * library switch_stubs.py reads; rollback.c sets the hooks. */
#include <setjmp.h>
static jmp_buf rollback_top;
int gdl_rollback_top_set;
void (*gdl_rollback_back_hook)(void); /* the main loop came back to its top */
void (*gdl_rollback_barrier_hook)(void);

jmp_buf *gdl_rollback_top(void)
{
    return &rollback_top;
}

void gdl_rollback_set_top(int back)
{
    gdl_rollback_top_set = 1;
    if (back && gdl_rollback_back_hook)
        gdl_rollback_back_hook();
}

void gdl_rollback_barrier(void)
{
    if (gdl_rollback_barrier_hook)
        gdl_rollback_barrier_hook();
}

void gdl_rollback_jump(void)
{
    longjmp(rollback_top, 1);
}
