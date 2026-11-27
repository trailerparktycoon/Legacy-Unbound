/* Communal, at the size shell3D.pdb gives; the linker allocated it after
 * every object's own .bss. The explicit zero initialiser keeps it in this
 * object's .bss (docs/build.md, "Data units"). */

#include "shared/objgrp.h"

unsigned char lbl_00BAC3A8[0x4] = {0};
unsigned int lbl_00BAC3AC[0x5] = {0}; /* a global; type not in the PDB, size from the next symbol */
struct atree lbl_00BAC3C0 = {0}; /* Sumner's atree (tower.c); 0x48 bytes on the Xbox, more where pointers are wider */
unsigned int lbl_00BAC408[0x6] = {0}; /* a global; type not in the PDB, size from the next symbol */
struct atree lbl_00BAC420 = {0}; /* Sumner's ghost's atree (tower.c) */
unsigned char lbl_00BAC468[0x4] = {0};
