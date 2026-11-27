/* code\game\options.c, second part: 0x5FEC0-0x5FEE0 (OptionsDone). */
#include "game/options.h"

int OptionsDone(void)
{
    if (FireScrollActive())
        return 0;
    return !optmenu_active;
}
