/* Stands in for the decomp's game/options.h in the tests that build without
 * the generated tree (src/game/tests/CMakeLists.txt): the fields gfx_menu.c
 * and menu_fit.c use, by the game's names. The game's structs have more.
 * As in them, what a menu has while it is up starts at `active`, which
 * gfx_menu.c clears from. */
#ifndef GAME_OPTIONS_H
#define GAME_OPTIONS_H

typedef struct OPTMENU_ENTRY {
    char *desc;
    int arg;
    int dy;
    char *desc1;
    int y;
} OPTMENU_ENTRY;

typedef struct OPTMENU {
    int mode;
    float titlescale;
    char *title;
    int x, y, width, height;
    struct OPTMENU_ENTRY *entries;
    int flags;
    int msgy;
    float scale;
    char *blitdesc;
    int blitx, blity, blitw, blith;
    int active;
    int finish;
    int choice;
    int pidx;
    int nentries;
} OPTMENU;

#endif
