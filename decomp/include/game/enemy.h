/* code\game\enemy.c: what the enemy.c units share. */
#ifndef GAME_ENEMY_H
#define GAME_ENEMY_H

#include "game/items.h"

/* PDB's unnamed enemy_table row: { enum e_e_tpye type; char desc[0x10];
 * char prefix[0x10]; }. The lookups walk 44 rows. */
struct enemy_table_row {
    int type;                                /* 0x00 */
    char desc[0x10];                         /* 0x04 */
    char prefix[0x10];                       /* 0x14 */
}; /* 0x24 */

extern struct enemy_table_row enemy_table[44];
extern int EnemyType[8];
/* BossType (PDB 0xC5D408, +0x70380); sounds*.c use it by address. */
extern int lbl_00BED088;
#define BossType lbl_00BED088
extern struct MILESTONE Milestones[];
/* NumMilestones (PDB 0xC44E34, the same -0x70360 as Milestones); items.3.c
 * uses it by address too. */
extern int lbl_00BD4AD4;
#define NumMilestones lbl_00BD4AD4
extern unsigned __int64 AuxLevels;

/* String literals EnemyDescType and find_next_milestone use (.rdata). */
extern char lbl_0011D4B0[];
extern char lbl_0011D4D0[];

int stricmp(const char *a, const char *b);
float get_yaw(float *from, float *to);
/* A folded empty debug print (shared/fakelib.h). */
void AudioEndGame(char *fmt, ...);

#endif
