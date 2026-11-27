/* code\game\pmotion.c (PMOTION.OBJ), 0x6DE00-0x6E050: GetAttackDir,
 * UpdatePlayerShadow. Register-argument statics in the original, compiled here
 * inside the whole-file source so cl sees their callers and gives them the
 * original's register conventions; cc.py drops every function outside the
 * unit's range. */
struct player;
struct item;
static float GetAttackDir(struct player *pp, float *facedir, float *attdir, float attdist,
                          float dtime, int dmgtype, int enemyidx, struct item *tgtitem);
static void UpdatePlayerShadow(struct player *pp, float (*pmat)[4]);
#pragma auto_inline(off)
#include "pmotion.6.c"
