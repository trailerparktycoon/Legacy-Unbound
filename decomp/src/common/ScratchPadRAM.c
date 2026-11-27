/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "mb/pb_modules.h"

PBSPRBUF ScratchPadRAM[8] = {0}; /* C's type (mb/pb_modules.h) */
