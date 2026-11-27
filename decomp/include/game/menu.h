/* code\game\menu.c: the debug menu and its item callbacks. */
#ifndef GAME_MENU_H
#define GAME_MENU_H

#include "shared/item.h"
#include "shared/enemy.h"

/* Item callbacks: (variable, increment, maximum). The increments 998 and
 * 999 are the menu's select codes rather than steps. The original has them
 * static; they are global here because the menu tables in asm .data point
 * at them. */
void set_int(int *var, int inc, int max);
void set_arrows(int *var, int inc, int max);
void open_stuff(int *var, int inc, int max);
void kill_stuff(int *var, int inc, int max);
void menu_defaults(int *var, int inc, int max);
void adjust_stuff(int *var, int inc, int max);

/* PDB MENU_OPTIONS: one line of the debug menu, its title, the choices it
 * steps through, the callback and the variable it sets. */
struct MENU_OPTIONS {
    char *desc;                              /* 0x00 */
    int noptions;                            /* 0x04 */
    char *options[8];                        /* 0x08 */
    void (*func)(int *var, int inc, int max); /* 0x28 */
    int *var;                                /* 0x2C */
}; /* 0x30 */

extern struct MENU_OPTIONS MenuOptions[24];

/* item.data as the PDB's containerdata: shared/item.h. */

/* set_int's body, which open_stuff and kill_stuff inline. They are in a
 * second unit (set_arrows between them is parked), so the header carries
 * the copy they inline. */
static __inline void menu_set_int(int *var, int inc, int max)
{
    if (inc && (inc <= 997 || inc > 999) && var) {
        *var += inc;
        if (*var > max)
            *var = 0;
        else if (*var < 0)
            *var = max;
    }
}


struct player;

void ShowCameras(int show);
void ShowMilestones(int show);
void OpenChest(struct item *item, struct player *pp);
float DamageItem(struct item *item, float damage, int, int);
void kill_enemy(int num);
void default_options(void);

extern int AutoUnlockTimer;

/* menu.c file statics (asm .data for now). */
extern int menu_opt_open;
extern int menu_opt_kill;
extern int menu_opt_adjust;
extern int menu_opt_reload;

/* The rune and shard menu lines (menu.4.c, menu.5.c). RuneBits and ShardBits
 * are static in the original; global here for the same reason as the
 * callbacks above. */
char *RuneBits(void);
char *ShardBits(void);
void set_runebits(int *var, int inc, int max);
void set_shardbits(int *var, int inc, int max);
void set_crystals(int *var, int inc, int max);
void set_garg_items(int *var, int inc, int max);
void set_advance(int *var, int inc, int max);
void set_wave(int *var, int inc, int max);
void set_mipk(int *var, int inc, int max);

/* menu.c file statics in asm .bss (PDB menu_text_color..menu_text_scale,
 * 0x20084-0x2009C, at retail 0x13629C-0x1362B4 with the same delta as
 * menu_opt_open). */
extern int lbl_0013629C, lbl_001362A0, lbl_001362A4, lbl_001362A8, lbl_001362AC, lbl_001362B0;
extern float lbl_001362B4;
#define menu_text_color lbl_0013629C
#define menu_text_x lbl_001362A0
#define menu_text_y lbl_001362A4
#define menu_shardbit lbl_001362A8
#define menu_runebit lbl_001362AC
#define menu_text_font lbl_001362B0
#define menu_text_scale lbl_001362B4

/* menu.c .data (asm): RuneBits' and ShardBits' result buffers, then the
 * "%d", "%d", "%s (%s)" and "%d" formats. */
extern char lbl_0011FBA0[];
extern char lbl_0011FBB0[];
extern char lbl_0011FBBC[], lbl_0011FBC0[], lbl_0011FBC4[], lbl_0011FBCC[];

#endif
