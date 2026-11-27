/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

int lbl_00BD4B20 = 0; /* the quest-item sequence state (gauntworld.5c.c, sfx.9.c) */
unsigned char PrevLevel[0x4] = {0};
unsigned char QuestItemTimer[0x4] = {0};
unsigned int lbl_00BD4B2C[0x5] = {0}; /* a global; type not in the PDB, size from the next symbol */
/* One object, which asm reaches in the middle by the names at its later
 * words: cl 13 (the Xbox build) defines those names, one after another as
 * the original laid them out; other compilers get the whole object, so code
 * that indexes it stays inside. */
#if defined(_MSC_VER) && defined(_M_IX86)
unsigned int EnemyGenType = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BD4B44 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BD4B48 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BD4B4C = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BD4B50[0x4] = {0}; /* a global; type not in the PDB, size from the next symbol */
#else
int EnemyGenType[8] = {0}; /* by generator subtype (gauntworld.4c.c, enemy.2b.c) */
#endif
