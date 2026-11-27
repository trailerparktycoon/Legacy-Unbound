/* code\game\enemy.c, continued: 0x3E420-0x3E470 (enemy_update). The rest of
 * the range (enemy_dies to _damage_enemy, adjust_msidx to shoot_missile) is
 * register-argument statics whose callers or callee (uncouple_enemy) are not
 * in a unit yet. */
#include "game/enemy_2.h"
#include "game/gamemain.h"
#include "game/tutorial.h"

void DoTexMods(struct atreelist *list);

void enemy_update(void)
{
    int i;

    if (paused | help)
        return;
    for (i = 0; i < num_etypes; i++) {
        int t = enemy_type[i];

        if (lbl_00BDAF80[t])
            DoTexMods(lbl_00BDAF80[t]);
    }
}
