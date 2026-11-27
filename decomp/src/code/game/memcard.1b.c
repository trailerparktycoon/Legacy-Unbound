/* code\game\memcard.c: DisableSaveLoad (0x56C20-0x56C2E), which marks the
 * one card as absent so the game neither saves nor loads (the attract mode
 * calls it). */
#include "game/memcard.h"

void DisableSaveLoad(void)
{
    aabCardState[0][0] = -1;
    aabCardType[0][0] = -1;
}
