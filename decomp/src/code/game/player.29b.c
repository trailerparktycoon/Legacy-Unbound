/* code\game\player.c: all_players_go_to_same_level (0x67170-0x671E0), from
 * player_exit_whole.c. Not matching (nonmatching.txt): the instructions are
 * the original's, but cl keeps wave in edi and i in ebx where the original
 * has wave in ebx and i in edi, so the pushes and pops come in another order.
 * Declaration order, an if chain, a switch and indexing players[i] don't
 * change it; likely the compiler version. */
#include "player_exit_whole.c"
