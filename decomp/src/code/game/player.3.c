/* code\game\player.c, fifth part: 0x62140-0x626D0 (_PlayerAddPowerup).
 * _PlayerUsePowerup is in player.3b.c (non-matching); ClosestChest and end_see_thru
 * take register arguments and wait for a unit with their callers. */
#include "game/player.h"

/* per-character attribute ranges, indexed by player (see player.2b.c) */
struct plyr_ranges {
    char pad0[0x58];
    float unk58;                                 /* 0x58 */
};

extern struct plyr_ranges *lbl_00BB4EE0[];
extern float lbl_00BCDB30;

void PlayerAddPowerup(struct player *pp, int type, float value, int properties,
                       float duration)
{
    float mintimeleft;
    float t;
    int slot;
    int i;

    duration *= lbl_00BB4EE0[pp->index]->unk58;
    slot = 0;
    mintimeleft = -2.0f;
    for (i = 0; i < 32; i++) {
        if (pp->powerups[i].type == type && pp->powerups[i].specialflags == properties) {
            if (value > 0.0)
                pp->powerups[i].attributeadd += value;
            if (pp->powerups[i].timeleft >= 0 && duration > 0.0)
                pp->powerups[i].timeleft += duration * 0.5;
            else if (duration < 0.0)
                pp->powerups[i].timeleft = duration;
            if (properties & 8)
                lbl_00BCDB30 = pp->powerups[i].timeleft;
            return;
        }
    }
    for (i = 0; i < 32; i++) {
        t = pp->powerups[i].timeleft;
        if (t < 0) {
            if (pp->powerups[i].type == type)
                t = -1.0f;
            else
                t = -2.0f;
        }
        if (mintimeleft == -2.0 || t == 0.0 || (t >= 0.0 && t < mintimeleft)) {
            mintimeleft = t;
            slot = i;
        }
        if (mintimeleft == 0.0)
            break;
    }
    pp->powerups[slot].timeleft = duration;
    pp->powerups[slot].type = type;
    pp->powerups[slot].attributeadd = value;
    pp->powerups[slot].specialflags = properties;
    if (properties & 8)
        lbl_00BCDB30 = duration;
    pp->powerup_states[slot] = 1;
}
