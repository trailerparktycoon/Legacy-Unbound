/* code\game\player.c: do_see_thru (0x62A30-0x62DA0), from
 * player_seethru_whole.c. Not matching: the instructions are the
 * original's, but cl 13.00.9466 swaps esi and ebx between the chest (ip)
 * and its info row and header (ci, hdr); declaration order and scope don't
 * move it. */
#include "player_seethru_whole.c"
