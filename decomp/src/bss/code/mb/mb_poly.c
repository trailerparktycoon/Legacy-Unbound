/* Uninitialised data of code/mb/mb_poly.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "mb/mb_poly.h"

polyinst PolyInstanceList[0x80] = {0}; /* a global; type from mb/mb_poly.h (the C that uses it), size from the next symbol */
int NumPolyVerts = 0; /* a global; type from mb/mb_poly.h */
int NumPolyInsts = 0; /* a global; type from mb/mb_poly.h */
PolyVert PolyVertPool[0x200] = {0}; /* a global; type from mb/mb_poly.h, size from the next symbol */
int NumPolyHeaders = 0; /* a global; type from mb/mb_poly.h */
short PolyTypeZMod = 0; /* a global; type from mb/mb_poly.h; the 2 bytes after it are padding */
struct mbnode *MBPolyDefaultNode = 0; /* not in the PDB; a pointer where C uses it (MBInitPolys); the 4 bytes after it are padding before PolyHeaderList */
polyheader PolyHeaderList[0x10] = {0}; /* a global; type from mb/mb_poly.h, size from the next symbol */
float k2PI_0014D758 = 0;
