/* code\game\message.c: the fire scroll, the inventory panels and the
 * message boxes. */
#ifndef GAME_MESSAGE_H
#define GAME_MESSAGE_H

struct blitinst;

/* enum _panel_fx; only the values seen so far. */
#define PANEL_FX_NORMAL 0
#define PANEL_FX_OUT    2

/* panel_blits: one global in the PDB whose type the dump does not give.
 * The code indexes four per-player arrays in it, sized as Panel_Pieces (4),
 * Shard_Pieces (9) and two 12-piece sets (I_Pieces and Quest_Pieces; which
 * is which is not settled), with four words unaccounted for at +0xD0. */
struct panel_blits {
    struct blitinst *panel[4][4];            /* 0x000 */
    struct blitinst *shard[4][9];            /* 0x040 */
    int unk_d0[4];                           /* 0x0D0 */
    struct blitinst *set_a[4][12];           /* 0x0E0 */
    struct blitinst *set_b[4][12];           /* 0x1A0 */
}; /* 0x260 */

extern struct panel_blits panel_blits;

/* message.c file statics (asm .data for now). */
extern struct blitinst *scroll_zmask;
extern struct blitinst *fire_zmask[2];
extern struct blitinst *fire_image[2];
extern int panel_fx[4];                      /* enum _panel_fx */
extern int panel_fx_timer[4];
extern int full_screen_inventory_up;

void FireScrollReset(void);
int FireScrollActive(void);
void EndFireScroll(void);
void init_inventory_panel(int i);
void end_inventory_panel(int i);
void remove_inventory_panel(int plr);
int GetUserDialogResponse(void);

/* message.c file statics: the fire scroll's texture bases and frame clock. */
extern int fscroll_base;
extern int fscroll_vb;
extern int fscrollmask_base;

/* PDB struct _inv_pieces: one piece of an inventory panel. */
struct _inv_pieces {
    char *name;                              /* 0x00 */
    int xp;                                  /* 0x04 */
    int yp;                                  /* 0x08 */
    int maxdigits;                           /* 0x0C */
    float scale;                             /* 0x10 */
    int dx;                                  /* 0x14 */
    int dy;                                  /* 0x18 */
    int wd;                                  /* 0x1C */
    int ht;                                  /* 0x20 */
}; /* 0x24 */

extern struct _inv_pieces I_Pieces[12];
extern int IFONT_FONT;

/* controls.c */
extern unsigned __int64 AuxLevels;
extern int vb_elapsed_ctl;
extern unsigned int lbl_00BEAF50[4]; /* JoyEdges, each pad's new presses (controls_whole.c) */
extern unsigned int lbl_00BEAD80;
void ClearAllPlayerControls(int mode);

int ServeFireScroll(void);
void print_n_of_m(int idx, int cnt, int max, int panel_xp, int fade);
void MBBlitSetTex(struct blitinst *blit, int tex, int flags);
int sprintf(char *buf, const char *fmt, ...);
int FontStringWidth(char *s, int font, float scale);
#include "game/fontmsg.h"

int XBOX_GetUserDialogResponse(void);
struct blitinst *MBRemoveBlit(struct blitinst *blit);

#endif
