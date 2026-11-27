/* code\game\pmotion.c (PMOTION.OBJ), 0x6B470-0x6B530: PlayerFacePlayer. The
 * functions of 0x6B470-0x6BD40 (pmotion.17.c to pmotion.17c.c) are the ones
 * in pmotion.6.c, compiled here as statics inside the whole-file source so cl
 * sees their callers and gives them the original's register conventions;
 * cc.py drops every function outside the unit's range.
 * Not matching (nonmatching.txt): the original stores the wrapped destyaw
 * (fstp) and subtracts the facing angle from it in memory (fsubr), cl here
 * keeps it on the FPU stack (fst, fsubp); the rest of the function is the
 * same. */
struct player;
static void PlayerFacePlayer(struct player *p1, struct player *p2, float ang);
static int combo_player(struct player *pp, float maxdist, float mindp);
static enum TYPE_PMOTION GetPlayerDMotion(struct player *pp, float camyaw);
static int PlayerCollideWalls(struct player *pp, float *ppos, float *dpos, float prad);
#include "pmotion.6.c"
