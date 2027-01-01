/* The Graphics page's "Restart now" line (gfx_restart.c). */
#ifndef GDL_GFX_RESTART_H
#define GDL_GFX_RESTART_H

/* The line's entry arg: the page's settings are 61 on (gfx_menu.c), the
 * Buttons page's entry is 80. */
#define GDL_GFX_RESTART_ARG 79

/* Starts the game again with the settings as they are now and nothing of
 * an earlier session (net_title.c's gdl_game_restart). net_screen.c sets
 * it where the game can be started again; while it is NULL the line never
 * shows. It comes back only if it couldn't and the game goes on. */
extern void (*gdl_gfx_restart_hook)(void);

/* The two notes under a highlighted setting that needs a restart. */
extern const char gdl_gfx_note_applies[], gdl_gfx_note_title[];

/* The page opens: from_title is 1 from the title screen's Options, where
 * there is no progress to lose, and 0 from the Tower's or a level's. */
void gdl_gfx_restart_open(int from_title);
/* 1 while the page has the line: on the title screen's page, once a
 * setting that needs a restart differs from what the running game uses.
 * Never in a LAN or online session, nor headless. */
int gdl_gfx_restart_shown(void);
/* Where the highlight belongs on a page of n settings, with the line
 * under them (shown) or without it: a highlight on the line when it goes
 * away moves to the setting above it. */
int gdl_gfx_restart_choice(int choice, int n, int shown);
/* do_optmenu's answer res with the highlight at choice on a page of n
 * settings. 1: it was the line's and is done here (A starts the game
 * again; left and right do nothing). 0: a setting's, or leaving. */
int gdl_gfx_restart_press(int res, int choice, int n);
/* The note for this page. */
const char *gdl_gfx_restart_note(void);

#endif
