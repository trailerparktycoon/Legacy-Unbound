/* code\game\bosscam.c, twelfth part: 0x1DE80-0x1E410 (BossCamLimitAttn,
 * BossCamLimit). Both call the register-argument static LimitCamVal2, so
 * they live in bosscam.7.c with it and this unit includes that file; cc.py
 * drops LimitCamVal2's copy here, which lies outside the unit's range.
 * Non-matching: the logic and calls are the original's, but cl 13.00.9466
 * lays out the frame and the attn_vel_dir loop's pointers differently. */
#include "bosscam.7.c"
