/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

/* The players' models, struct playermodelinfo[4] (game/player.h), one
 * object that asm also reaches by lbl_00BCDA10, the first entry's model:
 * cl 13 (the Xbox build) defines both names, one after the other as the
 * original laid them out; other compilers get the struct, which is bigger
 * there (it holds pointers). */
#if defined(_MSC_VER) && defined(_M_IX86)
unsigned int lbl_00BCDA00[0x4] = {0}; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BCDA10[0x48] = {0}; /* a global; type not in the PDB, size from the next symbol */
#else
#include "game/player.h"

struct playermodelinfo lbl_00BCDA00[4] = {0};
#endif
unsigned char lbl_00BCDB30[0x8] = {0};
unsigned char MaxStopTime[0x4] = {0};
unsigned int lbl_00BCDB3C = 0; /* a global; type not in the PDB, size from the next symbol */
struct blitinst *lbl_00BCDB40[4][8] = {0}; /* C's type (as src/ declares it) */
struct blitinst *lbl_00BCDBC0[4][4] = {0}; /* C's type (as src/ declares it) */
unsigned char lbl_00BCDC00[0x4] = {0};
