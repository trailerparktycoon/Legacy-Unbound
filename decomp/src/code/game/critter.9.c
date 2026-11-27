/* code\game\critter.c, 0x35FD0-0x36040 (CritterDamagedPlayer). The rest
 * of 0x35DB0-0x36780 is register-argument statics (CritterMoveTargetPos,
 * MaxPlayerDist, CritterDamagePlayer, CritterAwardExp,
 * CritterNodePlayerCollide, CritterFirePlayerCollide, CritterGrabPlayer,
 * CritterReleasePlayer) and CritterMoveGetTarget, which calls the
 * register-argument CritterReCalcTarget before 0x35DB0. */
#include "game/critter.h"

extern float Time;
extern int lbl_00BEAB60;             /* critters in use */

static int CritterFindOwner(int owner)
{
    struct crit_inst *crit;
    int i;

    for (i = 0; i < lbl_00BEAB60; i++) {
        crit = &CritterInsts[i];
        if (crit->type && crit->id == owner)
            return i;
    }
    return i;
}

/* owner is compared with each critter's id. */
void CritterDamagedPlayer(int player, int owner, float damage)
{
    struct crit_inst *crit;
    int i = CritterFindOwner(owner);

    if (i < lbl_00BEAB60) {
        crit = &CritterInsts[i];
        crit->playerDamage[player].f[0] += damage;
        crit->playerDamage[player].f[1] = Time;
    }
}
