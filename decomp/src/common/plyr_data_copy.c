/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

struct worldobj;
void *lbl_00BB4E80[0x4] = {0}; /* a pointer array where C uses it */
__declspec(align(32)) unsigned char lbl_00BB4EA0[0x40] = {0};
struct plyr_data *lbl_00BB4EE0[0x4] = {0}; /* PlayerData: each player's class data (also read as struct plyr_ranges *) */
__declspec(align(32)) unsigned char player_floor_col[0x48] = {0};
unsigned char lbl_00BB4F48[0x4] = {0};
struct worldobj *lbl_00BB4F4C = 0; /* C's type (as src/ declares it) */
unsigned char lbl_00BB4F50[0xC] = {0};
