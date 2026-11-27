/* code\game\boss.c. Covers 0x1C6C0-0x1C750 so far (BossInit, AddBoss); BossGenerateEnemy
 * is in boss.1b.c. */
#include <math.h>
#include "shared/enemy.h"

/* boss.c data, still defined by asm or src/bss units. */
extern void *HealthMeterFG[2][3];
extern void *HealthMeterBG[2][3];
extern int BossActive;
extern int BossIsDead;
extern int BossIsDying;
extern float BossStartPos[3];
extern int BossKeySfx;
extern void *BossCritInst;
extern int NumSpewItems;
/* BossType (PDB 0xC5D408, +0x70380); sounds*.c use it by address. */
extern int lbl_00BED088;
#define BossType lbl_00BED088
/* BossGenerateEnemy's static local float genang[2] (.data). */
extern float genang[2];

struct crit_type *CritterTypeLoaded(int type, int sub);
void *CritterNewInst(int type, int sub, float (*mat)[4]);
void YawVec3(float *src, float *dst, float yaw);
int generate_enemy(float *pos, int type, int level, float *dir, float rad,
                   int ai, struct item *genitem, int must);

void BossInit(void)
{
    int i, j;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            HealthMeterBG[i][j] = 0;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 3; j++)
            HealthMeterFG[i][j] = 0;
    BossActive = 0;
    BossCritInst = 0;
    BossIsDead = 0;
    BossIsDying = 0;
    BossKeySfx = -1;
    NumSpewItems = 0;
}

void AddBoss(float (*mat)[4])
{
    BossCritInst = 0;
    BossStartPos[0] = mat[3][0];
    BossStartPos[1] = mat[3][1];
    BossStartPos[2] = mat[3][2];
    if (CritterTypeLoaded(4, 0))
        BossCritInst = CritterNewInst(4, 0, mat);
}
