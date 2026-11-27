/* code\game\boss.c: 0x1C750-0x1C840 (_BossGenerateEnemy), from boss.c's
 * parked draft. Not matching: cl stores tpos[0] after pushing tdir
 * (docs/matching.md). */
#include <math.h>
#include "shared/enemy.h"

/* BossType (PDB 0xC5D408, +0x70380); sounds*.c use it by address. */
extern int lbl_00BED088;
#define BossType lbl_00BED088
/* BossGenerateEnemy's static local float genang[2] (.data). */
extern float genang[2];

void YawVec3(float *src, float *dst, float yaw);
int generate_enemy(float *pos, int type, int level, float *dir, float rad,
                   int ai, struct item *genitem, int must);

void BossGenerateEnemy(float (*mat)[4])
{
    float tpos[3];
    float tdir[3];
    int i;
    int idx;
    struct enemy *e;

    if (BossType == 0x2C) {
        for (i = 0; i < 2; i++) {
            YawVec3(mat[2], tdir, genang[i]);
            tpos[0] = mat[3][0] + tdir[0] * 3.0;
            tpos[1] = mat[3][1] + tdir[1] * 3.0;
            tpos[2] = mat[3][2] + tdir[2] * 3.0;
            idx = generate_enemy(tpos, 0x1B, 3, tdir, 1.0f, -1, 0, 1);
            /* The Xbox writes enemies[-1] when no slot is free; other
             * builds skip it. */
#if !defined(_M_IX86) && !defined(__i386__)
            if (idx < 0)
                continue;
#endif
            e = &enemies[idx];
            e->pyr[0] = 0.0f;
            e->pyr[2] = 0.0f;
            e->pyr[1] = e->angbak = e->ang = (float)atan2(tdir[0], tdir[2]);
            e->birth_pos[0] = mat[3][0];
            e->birth_pos[1] = mat[3][1];
            e->birth_pos[2] = mat[3][2];
        }
    }
}
