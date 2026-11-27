/* Uninitialised data of code/game/auxscreen.c, at the sizes shell3D.pdb gives.
 * Explicit zero initialisers keep them in this object's .bss (docs/build.md,
 * "Data units"). They were file statics; they stay external while
 * the code that uses them is asm. */

#include "shared/objgrp.h"

int good_wiz_speech_idx = 0;
struct blitinst *map_dash_blit[0x8] = {0}; /* PDB type */
int movieactive = 0;
float good_wiz_yaw = 0;
int good_wiz_speech_frame = 0;
int mapmodel = 0;
int maploaddone = 0;
struct blitinst *map_glow_blit = 0; /* PDB type */
struct blitinst *mapblit[0x4] = {0}; /* PDB type */
int kill_gamemovie = 0;
int maptime = 0;
int maptimeleft = 0;
char tempbuf[0x40] = {0};
int good_wiz_plyr_attn = 0;
int good_wiz_speech_pause = 0;
int good_wiz_alpha = 0;
struct blitinst *mapblit2[0x4] = {0}; /* PDB type */
int map_glow_timer = 0;
char textbuf[0x400] = {0};
int map2_alpha = 0;
int maploaddelay = 0;
struct atree rune_stone_atree = {0}; /* PDB type (shared/objgrp.h) */
int all_rune_stones = 0;
float good_wiz_timer = 0;
int movietype = 0;
char tbuf_00134138[0x40] = {0};
unsigned int caption_msgidx = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int caption_startframe = 0; /* a global; type not in the PDB, size from the next symbol */
unsigned int caption_delay = 0; /* a global; type not in the PDB, size from the next symbol */
