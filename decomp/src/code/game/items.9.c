/* code\game\items.c, ninth part: 0x4EB10-0x4EB50 (IsGoldActive). */
#include "game/items.h"

int IsGoldActive(void)
{
    struct item *ip = Items;
    int found = 0;
    int i;

    for (i = 0; i < NumItems; i++, ip++) {
        if (ip->active != -1 && ip->info->type == 1 && ITEMINFO(ip)->subtype == 1)
            found = 1;
    }
    return found;
}