/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "shared/objgrp.h"

struct OBJGRP lbl_00BED2A0 = {0}; /* good_wiz_objgrp, C's type (shared/objgrp.h) */
__declspec(align(32)) struct atree lbl_00BED320 = {0}; /* an animation tree, C's type (shared/objgrp.h) */
unsigned char lbl_00BED368[0x4] = {0};
