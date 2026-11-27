/* Uninitialised data of code/game/enemy.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int death_touch = 0;
int num_etypes = 0;
int right_path[0x80] = {0};
float faceang = 0;
float enemy_wall_collp[0x3] = {0};
int MaxRightPathIndex = 0;
struct worldobj *enemy_wall_colobj = 0; /* PDB type */
int enemy_type[0x8] = {0};
char mbdesc[0x20] = {0};
int RandCnt_00135270 = 0;
float FWRDVAL[0x2D] = {0};
unsigned int enemy_damagetype[0x22] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int enemy_armortype[0x22] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int ene_vis_killed = 0; /* a global; type not in the PDB, size from the next symbol */
