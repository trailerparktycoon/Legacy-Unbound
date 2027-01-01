/* The game's own options, and whose they are in a session (prefs_save.c). */
#ifndef GDL_PREFS_SAVE_H
#define GDL_PREFS_SAVE_H

/* The options menus run on every console of a session. Whether what the
 * menu of player pidx changes is this console's to change: always outside
 * a session; in one, only its own player's, and not in a replayed frame. */
int gdl_prefs_mine(int pidx);
/* The same, asked right before GamePrefs' personal fields are changed. */
int gdl_prefs_change(int pidx);
/* Whether GamePrefs' personal fields can be put back to this console's own
 * between frames (a session): an open Audio page then follows them. */
int gdl_prefs_session(void);
/* init_prefs: this console's saved options over the defaults. */
void gdl_game_prefs_init(void);
/* check_prefs_loaded: this console's own over the ones just read, applied. */
void gdl_game_prefs_loaded(void);
/* DoOptions, each frame. */
void gdl_game_prefs_poll(void);
/* The main loop's frame end, before MBEndFrame's hook can go back to an
 * older state or put the host's in: a session's change this frame, kept. */
void gdl_game_prefs_frame_end(void);

#endif
