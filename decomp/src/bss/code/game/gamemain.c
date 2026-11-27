/* Uninitialised data of code/game/gamemain.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

int ResetCount = 0;
int old_game_mode = 0;
int tbuf_generators[0x4] = {0};
struct blitinst *stats_bg_blit[0x4] = {0}; /* PDB type */
int tbuf_step[0x4] = {0};
int tbuf_playtime[0x4] = {0};
int tbuf_timer[0x4] = {0};
int show_path_old = 0;
int tbuf_treasures[0x4] = {0};
int tbuf_enemies[0x4] = {0};
int hot_voice2 = 0;
int hot_voice1 = 0;
unsigned int start_game = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned char prefs_initted_001354D8 = 0;
struct mbnode *Compass = 0; /* PDB type */
