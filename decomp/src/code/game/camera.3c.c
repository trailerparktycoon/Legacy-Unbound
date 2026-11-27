/* code\game\camera.c, third part c: DecHorz and TransHorz (0x23E40-0x23F5E),
 * statics that statics.txt exports. TransHorz takes its offset in ecx, a
 * convention cl gives it from its callers in CameraSupervisor, so this unit
 * includes camera.11.c, which holds both drafts (they match there); the
 * build drops what lies outside the range.
 *
 * Only the Xbox build needs it: elsewhere camera.11.c's own static copies
 * are the ones its callers use, and including it again would define its
 * globals twice. */

#ifdef _MSC_VER
#include "camera.11.c"
#else
typedef int camera_3c_empty;
#endif
