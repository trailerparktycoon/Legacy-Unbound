/* code\game\menu.c, first part: 0x57F10-0x57F50 (set_int). set_arrows
 * is in menu.1b.c, get_adjust_value in menu.4b.c. open_stuff and kill_stuff are
 * in menu.2.c, menu_defaults in menu.3.c. */
#include "game/menu.h"

void set_int(int *var, int inc, int max)
{
    menu_set_int(var, inc, max);
}
