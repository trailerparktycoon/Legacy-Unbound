/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

/* Xbox layout only, for now: these hold 32-bit words where the game has
 * pointers, so 64-bit builds use the port's host-sized .bss stubs instead
 * (docs/data.md, "Unplaced .bss"). */
struct crit_type;
#include "game/critter.h"

#ifdef _MSC_VER
__declspec(align(1)) int lbl_00BEAB00[16] = {0}; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00BEAB40[0x2] = {0};
__declspec(align(1)) unsigned char lbl_00BEAB42[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(1)) unsigned char lbl_00BEAB44[0x4] = {0};
unsigned int lbl_00BEAB48[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(1)) unsigned char CritterPlayerNTargets[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00BEAB60[0x4] = {0};
unsigned int lbl_00BEAB64[0x7] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(1)) unsigned char lbl_00BEAB80[0x40] = {0};
__declspec(align(1)) unsigned char lbl_00BEABC0[0x4] = {0};
unsigned int lbl_00BEABC4[0x7] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(4)) struct crit_type *lbl_00BEABE0[54] = {0}; /* C's type (as src/ declares it) */
__declspec(align(1)) unsigned char lbl_00BEACB8[0x4] = {0};
unsigned int lbl_00BEACBC = 0; /* a global; type not in the PDB, size from the next symbol */
void *lbl_00BEACC0[] = {0}; /* C's type (as src/ declares it) */
void *lbl_00BEACC4 = 0; /* C's type (as src/ declares it) */
void *lbl_00BEACC8 = 0; /* C's type (as src/ declares it) */
void *lbl_00BEACCC = 0; /* C's type (as src/ declares it) */
unsigned int lbl_00BEACD0[0x4] = {0}; /* a global; type not in the PDB, size from the next symbol */
#endif
/* CritterAnimInsts (critter.h): typed, so 64-bit builds size it for their
 * wider entries. */
struct crit_animinst lbl_00BEACE0[CRIT_MAX_ANIMINSTS] = {0};
#ifdef _MSC_VER
__declspec(align(1)) unsigned char lbl_00BEAD34[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEAD38[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEAD3C[0x4] = {0};
__declspec(align(1)) unsigned char lbl_00BEAD40[0x8] = {0};
unsigned int lbl_00BEAD48[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(1)) unsigned char JoyPrevLevels[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00BEAD60[0x20] = {0};
__declspec(align(1)) unsigned char lbl_00BEAD80[0x10] = {0};
__declspec(align(1)) unsigned char lbl_00BEAD90[0x8] = {0};
unsigned int lbl_00BEAD98[0x2] = {0}; /* a global; type not in the PDB, size from the next symbol */
__declspec(align(1)) unsigned char lbl_00BEADA0[0x10] = {0};
#endif
