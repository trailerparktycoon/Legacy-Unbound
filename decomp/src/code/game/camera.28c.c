/* code\game\camera.c, part 28c: get_cam_dist (0x24080-0x24626), a
 * register-argument static (the camera number in eax) that statics.txt
 * exports for the asm callers. The C is in camera_28_whole.c. A non-matching
 * unit (nonmatching.txt): the original's logic and branch layout, and with
 * the 0.0 return as a goto to the end and dist set after the min/max
 * initialisers, the esi save, the dist stack copy and the early-return
 * placement match. cl still never spills the float boss_off (the original
 * stores it and re-widens it into its double in the two zoom fallbacks), so
 * the frame is 0x38 against 0x40 bytes and the stack slots are in another
 * order. Tried the PDB's locals (dist as the only result), the boss_off
 * ternary both ways and the state tests as an else-if chain and as nested
 * ifs. */

#include "camera_28_whole.c"
