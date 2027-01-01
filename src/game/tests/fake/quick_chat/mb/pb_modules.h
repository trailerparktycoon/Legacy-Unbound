/* For tests without the decomp: what src/game's quick_chat.c reads of the
 * renderer's globals. The game's own is the decomp's include/mb/pb_modules.h. */
#ifndef FAKE_PB_MODULES_H
#define FAKE_PB_MODULES_H

typedef struct {
    float scale_x, scale_y;
} PBGLOBAL_BLIT;

typedef struct {
    PBGLOBAL_BLIT *blit_p;
} PBGLOBAL;

extern PBGLOBAL *pbg;

#endif
