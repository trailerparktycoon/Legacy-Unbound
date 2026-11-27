/* code\game\enemy.c, continued: 0x3D190-0x3D4E0 (init_enemy_vars).
 * Non-matching (nonmatching.txt): the inlined get_enemy_fight and the org_lvl
 * tests compare health with fld + fcompp under cl 13.00.9466 where the
 * original uses fcomp [mem], and the ai tests keep their constants
 * differently; enemy_27_whole.c. */
#include "enemy_27_whole.c"
