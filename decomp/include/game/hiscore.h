/* code\game\hiscore.c: entering a player's name. */
#ifndef GAME_HISCORE_H
#define GAME_HISCORE_H

void InitGetName(int player);
int DoGetName(int player);

/* controls.c: the auxiliary controller buttons held this frame. */
extern unsigned __int64 AuxLevels;

/* hiscore.c data (asm .data for now). */
extern char *default_names[20];
extern short hs_name_column[4];
extern short hs_name_cx[4];
extern int flash_pal[4];

int RandInt(int max);
void AudioCursorV(void);
void AudioCursorH(void);
void AudioClick(int player, int num);
#include "game/fontmsg.h"

int new_menu_accept(int hc, int startok);
int new_left(int hc);
int new_right(int hc);
int new_menu_back(int hc);

/* controls.c: get_initials tests PlayerControl[p].repedges for up and
 * down. */
#include "shared/playercontrol.h"

/* pb vblank counter. */
extern int vb_counter;

/* clock.c */
extern int vb_elapsed;

#endif
