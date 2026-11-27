/* code\game\player.c, thirty-second part, second unit: _show_crystals
 * (0x687E0-0x6895C), from player_whole.c. Non-matching: cl 9466 subtracts
 * 0x200 and 0x100 from the index with sub where the original adds
 * 0xFFFFFE00 and 0xFFFFFF00. del_item_blits (the one-byte ret at 0x6895C)
 * stays asm: cl pads functions to 16 bytes. */
#include "player_whole.c"
