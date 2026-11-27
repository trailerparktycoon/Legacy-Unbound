/* code\game\player.c: kill_player and abort_player (0x6A270-0x6A3F0), from
 * player_teardown_whole.c. Not matching: the instructions are the
 * original's, but the original computes the player's address in eax and
 * adds players with a lea before saving esi (abort_player: before ebp and
 * esi), where cl 13.00.9466 builds it in esi after the pushes (kill_player
 * also loads CurWorld first). abort_player also takes ecx for del_target's
 * argument and stores quest_item and health before pushing num. Declaration
 * and statement shapes and the permuter don't move it. */
#include "player_teardown_whole.c"
