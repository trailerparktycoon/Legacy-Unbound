/* Uninitialised data of code/game/gauntworld.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "game/btext.h"

struct WAD world_data_wad = {0}; /* PDB type (game/btext.h) */
int enemy_typeidx = 0;
int lightning_num = 0;
char load_world_dir[0x40] = {0};
char lightning_desc[0x20] = {0};
int other_mem_size = 0;
int item_mem_size = 0;
struct worldobj *lightning_wobj[0x4] = {0}; /* PDB type */
float WorldStartTime = 0;
int enemy_mem_size[0x8] = {0};
int world_data_idx = 0;
int print_world_mem_sizes = 0;
float WorldEndTime = 0;
struct fileinfo *atree_finfo = 0; /* PDB type */
int load_model_time = 0;
float lightning_time[0x4] = {0};
int weap_mem_size = 0;
char tbuf_001355C0[0x40] = {0};
void *world_data_array[0xe] = {0}; /* not in the PDB; the loaded world wads, void *[14] where C uses it */
struct world_data *world_data = 0; /* not in the PDB; a pointer where C uses it */
struct level_data *level_data = 0; /* not in the PDB; a pointer where C uses it */
struct level_data *next_level_data = 0; /* not in the PDB; a pointer where C uses it */
unsigned int TowerWave = 0; /* a global; type not in the PDB, size from the next symbol */
int did_fog_init = 0;
int fog_fadein_color = 0;
