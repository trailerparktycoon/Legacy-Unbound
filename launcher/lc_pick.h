/* The system's own "open a file" window, for the player's disc image. */
#ifndef LC_PICK_H
#define LC_PICK_H

#include <SDL.h>
#include <stddef.h>

/* 1 with the file picked in out (on a Mac a folder too), 0 cancelled, -1
 * when there is no such window here (Linux: the launcher's own page,
 * ui_disc.h, is used). */
int lc_pick_disc(SDL_Window *over, char *out, size_t n);
/* A path SDL gives (UTF-8) as fopen takes it: on Windows in the system's
 * own code page. */
void lc_path_own(const char *utf8, char *out, size_t n);

#endif
