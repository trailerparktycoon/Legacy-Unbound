/* code\game\menu.c, third part: 0x58C10-0x58C40 (menu_defaults). */
#include "game/menu.h"

void menu_defaults(int *var, int inc, int max)
{
    if (inc >= 998 && inc <= 999) {
        menu_opt_open = 0;
        menu_opt_kill = 0;
        menu_opt_adjust = 0;
        menu_opt_reload = 0;
        default_options();
    }
}
