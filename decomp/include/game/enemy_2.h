/* code\game\enemy.c, 0x3C8D0-0x3CD00: the per-type tables and strings the
 * enemy.2 units share. */
#ifndef GAME_ENEMY_2_H
#define GAME_ENEMY_2_H

#include "game/enemy.h"
#include "game/glue.h"
#include "shared/gauntworld.h"
#include "shared/enemy.h"

extern struct mbnode *MBObjectParentNode;
struct mbnode *MBNewNode(struct mbnode *parent, float (*mat)[4], int type);

/* Per-type tables, 45 slots (unnamed in the PDB). */
extern int lbl_00BDB040[45];
extern int lbl_00BDB1E0[45];
extern struct atreelist *lbl_00BDAF80[45];
extern struct mbnode *lbl_00BDB1B8;
extern int lbl_00BDB1B4;
extern int lbl_00BDB1BC;
extern int lbl_00BDB1C0;
extern int lbl_00BDA780[256];
extern int lbl_00BDAB80[256];
extern int lbl_00BDA6F8;
extern int lbl_00BDA700;
extern int EnemyGenType[8];   /* by generator subtype (gauntworld.4c.c) */
extern int num_etypes;
extern int enemy_type[8];

extern char lbl_0011D4F0[];
extern char lbl_0011D51C[];
extern char lbl_0011D52C[];
extern char lbl_0011D53C[];
extern char lbl_0011D54C[];
extern char lbl_0011D55C[];
extern char lbl_0011D568[];
extern char lbl_0011D57C[];

int sprintf(char *buf, const char *fmt, ...);
void FatalErrorf(char *fmt, ...);
char *EnemyTypeDesc(int type);
char *LevelEnemyDesc(int type);
void InitEnemyMissiles(int type);

#endif
