/* A stand-in for the decomp's game/options.h, for tests of the port's menu
 * pages in builds without it: the menu types with their real field names, in
 * the decomp's order, less what no page of the port touches. */
#ifndef FAKE_GAME_OPTIONS_H
#define FAKE_GAME_OPTIONS_H

struct blitinst;

typedef struct OPTMENU_ENTRY {
    char *desc;
    int arg;
    int dy;
    char *desc1;
    unsigned int color;
    int y;
    int xend;
    int set;
    int sel;
} OPTMENU_ENTRY;

typedef struct OPTMENU {
    int mode;
    float titlescale;
    char *title;
    int x;
    int y;
    int width;
    int height;
    struct OPTMENU_ENTRY *entries;
    int flags;
    int msgy;
    float scale;
    char *blitdesc;
    int blitx;
    int blity;
    int blitw;
    int blith;
    int active;
    int finish;
    int choice;
    int pidx;
    int timer;
    int nentries;
    struct blitinst *blit;
} OPTMENU;

#endif
