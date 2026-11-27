/* code\game\pmotion.c (PMOTION.OBJ), 0x6C330-0x6C3D0: PlayerCheckMovingFloor.
 * The functions of 0x6C330-0x6C500 (pmotion.15.c, pmotion.15b.c) are the ones
 * in pmotion.6.c, compiled here as statics inside the whole-file source so cl
 * sees their callers and gives them the original's register conventions;
 * cc.py drops every function outside the unit's range. */
struct player;
struct worldobj;
struct worldcol;
static int PlayerCheckMovingFloor(struct player *pp, struct worldobj *wobj, float *dpos);
static int PlayerNewFloor(struct worldcol *floor, struct player *pp, float *dpos);
#include "pmotion.6.c"
