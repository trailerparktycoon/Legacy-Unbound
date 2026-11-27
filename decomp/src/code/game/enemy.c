/* code\game\enemy.c. Covers 0x3BF80-0x3C050 so far (EnemyDescType,
 * EnemyTypeDesc, EnemyTypePrefix); the milestone finders are in enemy.1b.c. */
#include "game/enemy.h"

int EnemyDescType(char *desc)
{
    int i;

    if (!stricmp(desc, lbl_0011D4B0)) {
        if (EnemyType[0] == BossType)
            return -1;
        return EnemyType[0];
    }
    for (i = 0; i < sizeof(enemy_table) / sizeof(enemy_table[0]); i++) {
        if (!stricmp(desc, enemy_table[i].desc))
            return enemy_table[i].type;
    }
    return -1;
}

char *EnemyTypeDesc(int type)
{
    int i;

    for (i = 0; i < sizeof(enemy_table) / sizeof(enemy_table[0]); i++) {
        if (enemy_table[i].type == type)
            return enemy_table[i].desc;
    }
    return 0;
}

char *EnemyTypePrefix(int type)
{
    int i;

    for (i = 0; i < sizeof(enemy_table) / sizeof(enemy_table[0]); i++) {
        if (enemy_table[i].type == type)
            return enemy_table[i].prefix;
    }
    return 0;
}
