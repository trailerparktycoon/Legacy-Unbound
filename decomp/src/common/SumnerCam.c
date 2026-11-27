/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "game/gamemain_hud.h"

struct mbnode;

struct TRANSMITTER *lbl_00BD47C0[3][14] = {0}; /* C's type (as src/ declares it) */
unsigned char lbl_00BD4868[0x4] = {0};
unsigned int lbl_00BD486C = 0; /* a global; type not in the PDB, size from the next symbol */
/* One object, which asm reaches in the middle by the names at its later
 * words: cl 13 (the Xbox build) defines those names, one after another as
 * the original laid them out; other compilers get the whole object, so code
 * that indexes it stays inside. */
#if defined(_MSC_VER) && defined(_M_IX86)
unsigned int lbl_00BD4870 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BD4874 = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int lbl_00BD4878 = 0; /* a global; type not in the PDB, size from the next symbol */
#else
float lbl_00BD4870[3] = {0}; /* a position (items_all.h, gamemain.12.c) */
#endif
struct atreelist *lbl_00BD487C = 0; /* C's type (as src/ declares it) */
struct atreelist *lbl_00BD4880 = 0; /* C's type (as src/ declares it) */
unsigned char lbl_00BD4884[0x4] = {0};
unsigned int lbl_00BD4888[0x6] = {0}; /* a global; type not in the PDB, size from the next symbol */
struct TRANSMITTER *lbl_00BD48A0[14] = {0}; /* C's type (as src/ declares it) */
struct atreeheader *lbl_00BD48D8 = 0; /* C's type (as src/ declares it) */
struct item *lbl_00BD48DC = 0; /* C's type (game/gamemain_hud.h) */
struct mbnode *lbl_00BD48E0[4] = {0}; /* each player's item parent node (player.15b.c, items_all.h) */
unsigned char lbl_00BD48F0[0x4] = {0};
unsigned char lbl_00BD48F4[0x4] = {0};
