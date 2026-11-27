/* code\game\gauntworld.c, fourth part, third unit: 0x49B10-0x49D30
 * (GetEnemyTypes), a file static that GauntWorldInit and
 * LoadGauntWorldStart call (symbols_manual.txt gives it its C name).
 *
 * A non-matching unit (nonmatching.txt), from the parked draft in
 * gauntworld.2.c: the loop keeps &EnemyType[i] and &EnemySubType[i] in
 * registers where the original indexes them with i*4 each time and holds
 * 0 in edi (docs/matching.md). */
#include "shared/gauntworld.h"
#include "shared/gamedefs.h"
#include <string.h>

extern int lbl_00BD4BE0[8];            /* sounds.c keeps the address name */
#define EnemySubType lbl_00BD4BE0
extern int EnemyGenType[8];
extern char lbl_0011DFB8[];

void InitEnemyAudio(void);
void SetEnemyAudio(int idx, char *name);
void AudioEndGame(void);
#define printf ((void (*)())AudioEndGame)

/* gauntworld.4.c: a register-argument static (type in ecx). */
int __fastcall GetEnemySubtype(int type);

void GetEnemyTypes(void)
{
    int havedeath = 0;
    int i, t;
    struct enemy_data *enemies = world_data->enemies;

    InitEnemyAudio();
    for (i = 0; i < 8; i++) {
        if (i < 6 && (t = level_data->enemytype[i]) >= 0) {
            EnemyType[i] = enemies[t].type;
            EnemySubType[i] = enemies[t].subtype;
            if (EnemySubType[i] != 9 && EnemySubType[i] != 5)
                SetEnemyAudio(i, enemies[t].audname);
            EnemyData[i] = &enemies[t];
        } else {
            if (level_data->bosstype < 0 && world_data->type != 13 && !havedeath)
                EnemyType[i] = 30;
            else
                EnemyType[i] = -1;
            EnemySubType[i] = 0;
            EnemyData[i] = 0;
        }
        if (EnemyType[i] == 30)
            havedeath = 1;
        if (EnemyType[i] >= 0) {
            if (!EnemySubType[i])
                EnemySubType[i] = GetEnemySubtype(EnemyType[i]);
            if (EnemySubType[i] <= 0)
                printf(lbl_0011DFB8, EnemyType[i], EnemySubType[i]);
        }
    }
    memset(EnemyGenType, -1, sizeof(EnemyGenType));
#define GEN(n) if (EnemySubType[n] < 6) EnemyGenType[EnemySubType[n]] = EnemyType[n];
    GEN(0) GEN(1) GEN(2) GEN(3) GEN(4) GEN(5) GEN(6) GEN(7)
    if (Options.gen_active < 2) {
        for (i = 0; i < 8; i++) {
            if (EnemySubType[i] == 2)
                EnemySubType[i] = 4;
            else
                EnemyType[i] = -1;
        }
    }
}
