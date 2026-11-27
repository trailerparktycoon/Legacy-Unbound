/* code\game\player.c, fourteenth part, third unit: 0x69540-0x69A9F
 * (_write_health_and_items), from player_whole.c. Not matching: cl 9466
 * gives the original's code but for a register permutation (the original
 * keeps p in ebp and show in esi, and saves ebx only around the stretch that
 * keeps 11 in it; cl keeps p in esi, show in ebx and 11 in ebp). Tried pal
 * from players[plyr] before p, show initialised in its declaration, other
 * declaration orders and the permuter. The original's late push of ebx (only
 * around the stretch that needs it) is cl 13.00.9254 shrink-wrapping that
 * 9466 doesn't repeat here. */
#include "player_whole.c"
