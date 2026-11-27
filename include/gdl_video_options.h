/* The [video] settings as a list the game's own Options > Graphics page
 * shows and changes (src/game/gfx_menu.c, src/platform/sdl/video_options.c).
 * Settings that don't apply on this platform are left out of the list
 * (fullscreen and vsync on the Switch). Each change applies at once where
 * the renderer can take it; the others are marked restart-only and apply
 * at the next start. Leaving the page writes the changed ones to gdl.ini. */
#ifndef GDL_VIDEO_OPTIONS_H
#define GDL_VIDEO_OPTIONS_H

#ifdef __cplusplus
extern "C" {
#endif

/* The options this platform shows. */
int gdl_video_option_count(void);
/* Option i's name and its current choice, as the page shows them. The
 * game's font has letters, digits, '/', '.', ',' and brackets, but no ':',
 * '-' or '+', so the words keep to those. */
const char *gdl_video_option_label(int i);
const char *gdl_video_option_value(int i);
/* 1 if option i only takes effect when the game starts again. */
int gdl_video_option_restart(int i);
/* 1 if option i's choice differs from what the running game uses (a
 * restart-only option changed this run). */
int gdl_video_option_pending(int i);
/* The next (dir > 0) or previous choice for option i, wrapping, applied
 * at once where it can be. */
void gdl_video_option_step(int i, int dir);
/* Opening the page reads each option's current choice from the running
 * game; closing it saves the changed ones to gdl.ini. close returns how
 * many it saved, or -1 if there is no settings file to save them in. */
void gdl_video_options_open(void);
int gdl_video_options_close(void);

#ifdef __cplusplus
}
#endif

#endif /* GDL_VIDEO_OPTIONS_H */
