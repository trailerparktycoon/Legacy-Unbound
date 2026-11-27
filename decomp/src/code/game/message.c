/* code\game\message.c, first part: 0x58C40-0x58C60 (FireScrollReset,
 * FireScrollActive). ticks_for_firescroll was folded. */
#include "game/message.h"

void FireScrollReset(void)
{
    fire_image[0] = 0;
}

int FireScrollActive(void)
{
    return fire_image[0] != 0;
}
