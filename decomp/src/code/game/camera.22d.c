/* code\game\camera.c, twenty-second part, fourth unit: adjust_position
 * (0x24F00-0x24F7C), a register-argument static (the position in edx) that
 * statics.txt exports for avoid_vibration in camera.22.c. The C is in
 * camera_22_whole.c. A non-matching unit (nonmatching.txt), same
 * instructions and frame. Three separate zero stores (not a chained
 * assignment) keep sum[2] in its stack slot through the loop, as the
 * original does. Two differences remain, both cl choices: the loop pointer
 * starts at posbuf+8 where the original's starts at +4 (a pointer based at
 * &posbuf[0][1] gives the same code; our cl picks +4 only for the indexed
 * loop, which it unrolls by four), and one fld/mov pair in the tail is
 * scheduled the other way round. */

#include "camera_22_whole.c"
