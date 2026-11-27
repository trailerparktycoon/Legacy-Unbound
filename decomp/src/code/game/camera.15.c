/* code\game\camera.c, part 15: move_camera and change_camera_mode
 * (0x2A1E0-0x2AAEE). change_camera_mode is a register-argument static (the
 * camera number in ecx) that takes its convention from do_camera, so this
 * unit includes camera.17.c, which holds the drafts; the build drops what
 * lies outside the range. statics.txt exports change_camera_mode for
 * camera.17.c's do_camera. A non-matching unit (nonmatching.txt).
 *
 * Only the Xbox build needs it: elsewhere camera.17.c's own copies are the
 * ones its callers use, and including it again would define them twice. */

#ifdef _MSC_VER
#include "camera.17.c"
#else
typedef int camera_15_empty;
#endif
