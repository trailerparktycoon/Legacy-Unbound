/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "mb/pb_objregs.h"

ROMTEXSHIFT MB_tex_shift_node[0x40] = {0}; /* type from mb/pb_objregs.h (pb_objregs_whole.cpp's) */
