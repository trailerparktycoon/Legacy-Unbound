/* code\game\pmotion.c (PMOTION.OBJ), 0x6CA50-0x6CBF0: PlayerCollideItems. The
 * functions of 0x6CA50-0x6D450 (pmotion.18.c to pmotion.18d.c) are the ones in
 * pmotion.6.c, compiled here as statics inside the whole-file source so cl
 * sees their callers and gives them the original's register conventions;
 * cc.py drops every function outside the unit's range. */
struct player;
struct item;
static int PlayerCollideItems(struct player *pp, float *ppos, float *npos, float *colp,
                              float rad, float hht, int any, struct item **res);
static int VerifyItemCol(struct item *titem, float *ppos, float *ddpos);
static void DoExit(struct player *pp);
static int DoTransporter(struct player *pp, float *ppos, float *dpos, float prad,
                         float phheight);
static float PlayerGetTarget(struct player *pp, float *ppos, float *facedir,
                             float *attdir, int *enemyidx, struct item **tgtitem);
/* the original calls VerifyItemCol out of line from PlayerMotion */
#pragma auto_inline(off)
#include "pmotion.6.c"
