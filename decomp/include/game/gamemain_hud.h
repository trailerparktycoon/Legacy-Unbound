/* code\game\gamemain.c: what the thermometer and sandglass units
 * (gamemain.6.c, gamemain.7.c) share. */
#ifndef GAME_GAMEMAIN_HUD_H
#define GAME_GAMEMAIN_HUD_H

#include <math.h>
#include "game/gamemain.h"
#include "game/items.h"
#include "shared/gauntworld.h"
#include "shared/world.h"
#include "shared/player.h"
#include "shared/gamedefs.h"

struct TEXDEF;

extern unsigned __int64 AuxLevels;
extern struct level_data *level_data;
extern int game_mode;
extern int help;
extern float SPF;
extern int hot_voice1;
extern int hot_voice2;
extern float WaveTimer;
extern float WaveTimerMax;
extern int WaveComplete;
extern struct blitinst *ThermoBlit[2];
extern float restore_pos[4][3];

/* Globals the PDB names but symbols.txt does not (other lanes use the
 * lbl_ names): RuneItem (PDB 0xC44C3C), SandglassBlit (0xC45020),
 * start_of_stage (0xC45050), therm_const (.data, PDB 0x177C18) and the
 * option word at 0xBD4D44 that menu.c reads as the menu's wave. */
extern struct item *lbl_00BD48DC;
extern struct blitinst *lbl_00BD4CC0[4];
extern int lbl_00BD4CF0;
extern float lbl_0011D720;
#define lbl_00BD4D44 (Options.startwave)  /* Options.startwave (0xBD4D44) */
#define RuneItem lbl_00BD48DC
#define SandglassBlit lbl_00BD4CC0
#define start_of_stage_flag lbl_00BD4CF0
#define therm_const lbl_0011D720
#define menu_wave lbl_00BD4D44

extern char lbl_0011D724[];             /* "THERMBASE" */
extern char lbl_0011D730[];             /* "THERMCOL" */
extern char lbl_0011D73C[];             /* "TIMER" */
extern char lbl_0011D744[];             /* "TIMER_SAND" */
extern char lbl_0011D750[];             /* "TIMER_SAND" */
extern char lbl_0011D75C[];             /* "SAND_ANIM" */
extern char lbl_0011D768[];             /* "%.1f" */

/* iteminfodata.value (iteminfo 0x40): the rune's index. */
#define INFO_VALUE(inf) (((short *)(inf))[0x20])

int PlayerHasRune(int pidx, int runeidx);
int PlayerHasShard(int pidx, int wldidx);
int GetWorldOrder(int wld);
int MBOX_FindTexture_Err(char *name, struct TEXDEF **tex, int err);
void MBBlitSetTex(struct blitinst *blit, int texidx, int texadd);
void MBBlitSetCrop(struct blitinst *blit, float left, float right, float top, float bot);
void MBBlitSetY(struct blitinst *blit, int y);
int MBBlitGetHide(struct blitinst *blit);
int Round(float x);
void AudioRuneGetCloser(float *pos);
void AudioRuneIsNear(float *pos);
void AudioSecretTimer(int left);
void AudioCountDown(int num);
void AudioTimeRunsOut(void);
void init_got_it(void);
#include "game/fontmsg.h"

#endif
