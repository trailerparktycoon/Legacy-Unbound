/* The launcher's window: an immediate-mode UI redrawn from one state each
 * frame (launcher_gui.c). */
#ifndef LAUNCHER_GUI_H
#define LAUNCHER_GUI_H

/* Runs the window until it closes; the exit code. */
int launcher_gui_run(void);
/* The size the window opens at with room_w x room_h of the screen free
 * (points on Windows and the Mac, pixels on Linux): about three quarters of
 * it in quarter steps of the 960 x 600 layout, not under 960 x 600, and
 * never more than there is. */
void launcher_gui_window_size(int room_w, int room_h, int *w, int *h);
/* Renders one page or state to a PNG with no window: home, graphics,
 * graphics-open, controls, controls-pad, controls-pad-open,
 * controls-capture, home-modal. Seconds pick the time of day. 0 on
 * success. */
int launcher_gui_screenshot(const char *state, const char *png, float scale, double seconds);
/* Every state screenshot knows, NULL-terminated. */
extern const char *const launcher_gui_states[];

/* --dev: the upscaler model and the texture review on the HD textures
 * page, for choosing the port's shipped picks (docs/hd-textures.md). */
void launcher_gui_set_dev(int on);
/* A message to show when the window opens (an invite link that couldn't
 * start the game). The strings must outlive the window. */
void launcher_gui_set_notice(const char *title, const char *text);
/* The review of one disc folder, with this PC's files, into a PNG. */
int launcher_gui_review_shot(const char *folder, const char *png, float scale, int tex);

#endif
