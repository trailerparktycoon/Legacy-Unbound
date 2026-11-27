/* code\game\camera.c, part 33: DiffRate (0x27BB0-0x27E32), a register-argument
 * static (the position in eax, the camera number on the stack). It takes that
 * convention from its callers in CameraSupervisor, so this unit includes
 * camera.11.c, which holds the drafts; the build drops what lies outside the
 * range. statics.txt exports DiffRate for the asm callers. A non-matching
 * unit (nonmatching.txt), from the matching camera-33 chain: registers and
 * stack slots match; one x87 choice differs (cl keeps the second use of the
 * half width as fld st(0) / fsubr, ours reloads with fld / fsub st(1)).
 *
 * Only the Xbox build needs it: elsewhere camera.11.c's own static copy is
 * the one its callers use, and including it again would define its globals
 * twice. */

#ifdef _MSC_VER
#include "camera.11.c"
#else
typedef int camera_33_empty;
#endif
