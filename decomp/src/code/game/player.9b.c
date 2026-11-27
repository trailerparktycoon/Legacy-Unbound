/* code\game\player.c, ninth part, after the parked _damage_player:
 * 0x66EC0-0x66F90 (_player_max_health, _heal_player). */
#include "game/player.h"

float player_max_health(struct player *pp)
{
    float m = (pp->lv - 1) * 100.0 + 500.0;

    if (m > 9999.0f)
        m = 9999.0f;
    return m;
}

int heal_player(struct player *pp, float amt)
{
    float max = player_max_health(pp);

    if (amt > 0.0f && pp->health >= max)
        return 0;
    pp->health += amt;
    if (pp->health > max) {
        pp->health = max;
        return 1;
    }
    return 2;
}
