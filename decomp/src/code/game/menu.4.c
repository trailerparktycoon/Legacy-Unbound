/* code\game\menu.c, fourth part: 0x57DB0-0x57EB0 (RuneBits, ShardBits: the
 * rune and shard bits of the active players as strings of digits). */
#include "game/menu.h"
#include "shared/player.h"

char *RuneBits(void)
{
    int bits = 0;
    int i;

    if (players[0].state == 1) bits = players[0].runes;
    if (players[1].state == 1) bits |= players[1].runes;
    if (players[2].state == 1) bits |= players[2].runes;
    if (players[3].state == 1) bits |= players[3].runes;
    for (i = 0; i < 13; i++)
        lbl_0011FBA0[i] = (bits & (1 << i)) != 0 ? '1' : '0';
    return lbl_0011FBA0;
}

char *ShardBits(void)
{
    int bits = 0;
    int i;

    if (players[0].state == 1) bits = players[0].shards;
    if (players[1].state == 1) bits |= players[1].shards;
    if (players[2].state == 1) bits |= players[2].shards;
    if (players[3].state == 1) bits |= players[3].shards;
    for (i = 0; i < 11; i++)
        lbl_0011FBB0[i] = (bits & (1 << (i + 1))) != 0 ? '1' : '0';
    return lbl_0011FBB0;
}
