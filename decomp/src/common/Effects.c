/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#if defined(_MSC_VER) && defined(_M_IX86)
#include "game/sfx.h"

struct effect Effects[0x40] = {0}; /* C's type (game/sfx.h) */
#else
/* Every unit that indexes Effects now has a view that lays the slot out
 * as game/effect.h (the PDB's layout) does: 0xF0 bytes on the Xbox, 0x130
 * with 8-byte pointers. Units with their own padded copy of the struct put
 * the atree and later slots in the wrong place there (the Tower's shard
 * effects walked float data as anode pointers). */
union { void *align; unsigned char bytes[0x40 * 0x130]; } Effects = {0};
#endif
