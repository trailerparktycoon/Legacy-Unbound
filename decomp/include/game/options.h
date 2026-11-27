/* code\game\options.c: the option menus (OPTMENU from shell3D.pdb). */
#ifndef GAME_OPTIONS_H
#define GAME_OPTIONS_H

#include "shared/objgrp.h"
#include "shared/gdl_int.h"

struct blitinst;

typedef struct OPTMENU_ENTRY {
    char *desc;                              /* 0x00 */
    int arg;                                 /* 0x04 */
    int dy;                                  /* 0x08 */
    char *desc1;                             /* 0x0C */
    unsigned int color;                      /* 0x10 */
    int y;                                   /* 0x14 */
    int xend;                                /* 0x18 */
    int set;                                 /* 0x1C */
    int sel;                                 /* 0x20 */
} OPTMENU_ENTRY; /* 0x24 */

typedef struct OPTMENU {
    int mode;                                /* 0x00 */
    float titlescale;                        /* 0x04 */
    char *title;                             /* 0x08 */
    int x;                                   /* 0x0C */
    int y;                                   /* 0x10 */
    int width;                               /* 0x14 */
    int height;                              /* 0x18 */
    struct OPTMENU_ENTRY *entries;           /* 0x1C */
    int flags;                               /* 0x20 */
    int msgy;                                /* 0x24 */
    int *rgb_off;                            /* 0x28 */
    int *rgb_on;                             /* 0x2C */
    int *rgb_hi;                             /* 0x30 */
    float scale;                             /* 0x34 */
    char *icondesc;                          /* 0x38 */
    float iconscale;                         /* 0x3C */
    int icondx;                              /* 0x40 */
    char *blitdesc;                          /* 0x44 */
    int blitx;                               /* 0x48 */
    int blity;                               /* 0x4C */
    int blitw;                               /* 0x50 */
    int blith;                               /* 0x54 */
    char *burndesc;                          /* 0x58 */
    int burnx;                               /* 0x5C */
    int burny;                               /* 0x60 */
    int burnw;                               /* 0x64 */
    int burnh;                               /* 0x68 */
    int active;                              /* 0x6C */
    int finish;                              /* 0x70 */
    int choice;                              /* 0x74 */
    int pidx;                                /* 0x78 */
    int timer;                               /* 0x7C */
    int texidx;                              /* 0x80 */
    int nentries;                            /* 0x84 */
    struct mbnode *icon;                     /* 0x88 */
    struct atree icontree;                   /* 0x8C */
    int icony;                               /* 0xD4 */
    int icont;                               /* 0xD8 */
    struct blitinst *blit;                   /* 0xDC */
    struct blitinst *burn;                   /* 0xE0 */
    int burntex;                             /* 0xE4 */
} OPTMENU; /* 0xE8 */

/* options.c data. */
extern OPTMENU title_menu;
extern int optmenu_active;
extern int titlemenu_startgame;
extern int titlemenu_changed;

void init_prefs(void);
void OptionsSetup(void);
int OptionsDone(void);
int TitleMenu(int y);

gdl_ulong32 __stdcall XGetAudioFlags(void);
void AudioSetVolMusic(int vol);
void AudioSetVolSfx(int vol);
void AudioSetStereo(int stereo);
void pbScreenSetAdjust(int dx, int dy);
int FireScrollActive(void);

#endif
