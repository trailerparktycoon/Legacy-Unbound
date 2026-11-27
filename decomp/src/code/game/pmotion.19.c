/* code\game\pmotion.c (PMOTION.OBJ), 0x6D630-0x6D7E0: PlayerDamageItem,
 * PlayerDamagePlayer. Register-argument statics in the original, compiled here
 * inside the whole-file source so cl sees their callers and gives them the
 * original's register conventions; cc.py drops every function outside the
 * unit's range. Parked: PlayerDamageEnemy before it (cl lays the shared
 * return -1 out at the end, ours puts it after the CritterNoHit test),
 * PlayerKnockback after it (the atan2 join code sits between the first and
 * the second branch in the original; ours after the last) and ModifyPlayerDpos
 * (the original spills dx and a copy of it, ours keeps it on the x87 stack). */
struct player;
struct item;
struct worldobj;
static int PlayerDamageEnemy(struct player *pp, int enemyidx, float amt, int type,
                             float *hitpos, int close, float dtime);
static void PlayerDamageItem(struct player *pp, struct item *item, float amt, int type);
static void PlayerDamagePlayer(struct player *pp, float *facedir, float amt, int dmgtype);
static int PlayerKnockback(struct player *pp, float *kbyaw, float pyaw);
static void PlayerWorldDamage(struct player *pp, struct worldobj *wobj, float *ppos,
                              float *colpos);
static int ModifyPlayerDpos(struct player *pp, float *ppos, float *dpos, float *npos,
                            float *newpos);
#pragma auto_inline(off)
#include "pmotion.6.c"
