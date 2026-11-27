/* code\game\camera.c, part 25: do_camera (0x2AAF0-0x2AE6E). The C is in
 * camera.17.c, next to its register-argument static change_camera_mode (the
 * camera number in ecx), so this unit includes that file; the build drops
 * what lies outside the range. A non-matching unit (nonmatching.txt): cl
 * 9466 puts the float y spill below both short[2] screen buffers, where the
 * original has it between them, so every stack offset in the target loops
 * differs; the instructions are otherwise the same.
 *
 * Only the Xbox build needs it: elsewhere camera.17.c's own copies are the
 * ones its callers use, and including it again would define them twice. */

#ifdef _MSC_VER
#include "camera.17.c"
#else
typedef int camera_25_empty;
#endif
