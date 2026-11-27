/* code\game\critter.c, 0x33310-0x33400 (CritterFindMoveType). Static in the
 * original; global here because its callers are still asm. The functions
 * around it take register arguments and wait for units holding their
 * callers. */
#include "game/critter.h"

void AudioEndGame(void);
extern volatile float Time;
extern char lbl_0011C1AC[];

int CritterFindMoveType(struct crit_inst *critter, int movetype, int force)
{
    struct crit_type *type = critter->type;
    int nmoves = type->nmoves;
    int best = -1;
    float bestdtime = 0.0f;
    float dtime;
    int i;

    for (i = 0; i < nmoves; i++) {
        if ((type->moves[i].flags & 4) || type->moves[i].type != movetype)
            continue;
        if (type->moves[i].interval > 0.0) {
            dtime = critter->movetime[i];
            dtime += type->moves[i].interval;
            dtime -= Time;
        } else
            dtime = 0.0f;
        if (dtime <= 0.0 || force) {
            if (best < 0 || dtime < bestdtime) {
                bestdtime = dtime;
                best = i;
                if (force == 2)
                    break;
            }
        }
    }
    if (best < 0 && force) {
        ((void (*)())AudioEndGame)(lbl_0011C1AC, movetype);
        best = CritterFindMoveType(critter, 0x20, 1);
    }
    return best;
}
