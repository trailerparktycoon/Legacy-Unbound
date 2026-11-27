/* code\game\enemy.c, continued: 0x3CA30-0x3CD00 (GetEnemyType to
 * SetupEnemyTexMods). SetEnemyObj (0x3CD00) takes register arguments and
 * waits for a unit with EnemyDesc. */
#include "game/enemy_2.h"

int GetEnemyType(int type, int n)
{
    int ret = type;
    int i;

    if (type == 3) {
        ret = EnemyGenType[1];
    } else if (type == 4 || type == 5) {
        if (n >= 4 && EnemyGenType[4] >= 0)
            ret = EnemyGenType[4];
        else if (EnemyGenType[2] >= 0)
            ret = EnemyGenType[2];
        else if (EnemyGenType[3] >= 0)
            ret = EnemyGenType[3];
    }
    if (ret == -1) {
        char *desc;
        for (i = 0; i < sizeof(enemy_table) / sizeof(enemy_table[0]); i++) {
            if (enemy_table[i].type == type) {
                desc = enemy_table[i].desc;
                goto found;
            }
        }
        desc = 0;
found:
        AudioEndGame(lbl_0011D4F0, desc, type, n);
    }
    return ret;
}

void GetEnemyDir(char *buf, int type, int n)
{
    char *desc;
    int i;

    if (type != 0x1d && type != 0x21) {
        if (type == 0x20) {
            sprintf(buf, lbl_0011D52C, EnemyTypeDesc(0x20), LevelEnemyDesc(type));
        } else if (n == 4) {
            sprintf(buf, lbl_0011D53C, EnemyTypeDesc(type));
        } else if (n > 10) {
            sprintf(buf, lbl_0011D54C, EnemyTypeDesc(type), n - 10);
        } else {
            sprintf(buf, lbl_0011D55C, EnemyTypeDesc(type));
        }
        return;
    }
    for (i = 0; i < sizeof(enemy_table) / sizeof(enemy_table[0]); i++) {
        if (enemy_table[i].type == type) {
            desc = enemy_table[i].desc;
            goto found;
        }
    }
    desc = 0;
found:
    sprintf(buf, lbl_0011D51C, desc, LevelEnemyDesc(type));
}

void LoadEnemy(int type, int n)
{
    char dir[0x40];

    if (++num_etypes > 8)
        FatalErrorf(lbl_0011D568, num_etypes, 8);
    enemy_type[num_etypes - 1] = type;
    GetEnemyDir(dir, type, n);
    lbl_00BDB1E0[type] = LoadModel(dir, &lbl_00BDAF80[type], 0, -1);
    lbl_00BDB040[type] = n;
    InitEnemyMissiles(type);
}

int AllocEnemy(int type, int n)
{
    char dir[0x40];

    if (++num_etypes > 8)
        FatalErrorf(lbl_0011D57C, num_etypes, 8);
    enemy_type[num_etypes - 1] = type;
    GetEnemyDir(dir, type, n);
    lbl_00BDB1E0[type] = AllocModel(dir, &lbl_00BDAF80[type]);
    lbl_00BDB040[type] = -n;
    return lbl_00BDB1E0[type];
}

void FinishEnemyLoad(int type)
{
    lbl_00BDB040[type] = -lbl_00BDB040[type];
    InitEnemyMissiles(type);
}

void SetupEnemyTexMods(void)
{
    int i;

    for (i = 0; i < num_etypes; i++) {
        int t = enemy_type[i];
        if (lbl_00BDAF80[t])
            InitTexMods(lbl_00BDAF80[t], lbl_00BDB1E0[t]);
    }
}
