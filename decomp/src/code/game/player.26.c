/* code\game\player.c: _kill_got_it (0x61980-0x619D0). It takes its argument
 * in ebx, which cl does only for a static called from the same file, so this
 * unit compiles player.9.c, which holds the C and player_dies, its caller,
 * and cc.py drops what lies outside the unit. statics.txt exports it for
 * player.9.c's call. */
#include "player.9.c"
