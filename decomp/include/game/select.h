/* code\game\select.c: a player's select menu (sel_menus), as far as
 * do_sel_menu (select.3.c) reads it; shared with the .bss unit that
 * defines it. */
#ifndef GAME_SELECT_H
#define GAME_SELECT_H

#if defined(_MSC_VER) && defined(_M_IX86)
struct sel_menu {
    int pad[4];
    int y;                                       /* 0x10 */
    int pad2[53];
}; /* 0xE8 */
#else
/* It is an OPTMENU (select.5.c walks its entries), whose pointers make it
 * bigger on 64-bit builds and move y: the bss unit's sel_menus[4] would end
 * 0x160 bytes short of what select.5.c indexes. Other compilers take the
 * whole type. */
#include "game/options.h"
#define sel_menu OPTMENU
#endif

#endif
