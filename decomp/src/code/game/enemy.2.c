/* code\game\enemy.c, continued: 0x3C8D0-0x3C9D0 (InitEnemies, ResetEnemies).
 * get_enemy_fight (0x3C9D0) stays asm on the Xbox: cl 13 compares against its
 * second argument with fld + fcompp, not fcomp [mem], so it can't fit its 0x60
 * range. Other compilers (the 64-bit ports) take the C at the end. */
#include "game/enemy_2.h"

void InitEnemies(void)
{
    memset(lbl_00BDB040, 0, sizeof(lbl_00BDB040));
    memset(lbl_00BDB1E0, -1, sizeof(lbl_00BDB1E0));
    memset(lbl_00BDAF80, 0, sizeof(lbl_00BDAF80));
    memset(enemy_type, -1, sizeof(enemy_type));
    num_etypes = 0;
    lbl_00BDB1B4 = -1;
}

void ResetEnemies(void)
{
    int i;
    struct enemy *e = enemies;

    for (i = 0; i < 25; i++, e++) {
        e->state = 0;
        e->objgrp.node = 0;
        e->objgrp.flags = 2;
        e->flooroffset = 0;
        e->atree.root = 0;
        e->shadow = 0;
    }
    lbl_00BDB1B8 = MBNewNode(MBObjectParentNode, unitmat, 1);
    NumEnemies = level_data->maxenemies;
    lbl_00BDB1C0 = -1;
    lbl_00BDB1BC = -1;
    memset(lbl_00BDA780, 0, sizeof(lbl_00BDA780));
    memset(lbl_00BDAB80, 0, sizeof(lbl_00BDAB80));
    lbl_00BDA700 = 0;
    lbl_00BDA6F8 = 0;
}

#ifndef _MSC_VER
extern float enemy_fight[34];       /* PDB; 0x11CEC8 */
extern float enemy_health[34];      /* PDB; 0x11CFD8 */

/* An enemy fights at its type's rate times the level's damage scale, less as
 * it loses health: two thirds below two thirds of its full health, one third
 * below one third. Enemy type 0x1E keeps the full rate. */
float get_enemy_fight(int type, float health)
{
    float fight = enemy_fight[type] * level_data->ene_damage;
    float full = enemy_health[type] * level_data->ene_health;

    if (health <= full * 0.667 && type != 0x1e) {
        if (health <= full * 0.333)
            return fight * 0.333;
        return fight * 0.667;
    }
    return fight;
}
#endif /* !_MSC_VER */
