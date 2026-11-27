/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "mb/pb_modules.h"

/* C's type (mb/pb_modules.h), 0x674 bytes; the communal block is 0x678. */
PBGLOBAL_ATTRIBUTE pb_global_attribute = {0};
static unsigned int pb_global_attribute_tail = 0; /* the block's last 4 bytes */
