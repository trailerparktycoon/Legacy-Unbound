/* Portable mode (README, "Portable mode"; docs/pc-settings.md): a file
 * named portable.txt in the game's folder (on a Mac, the folder the app is
 * in) keeps the settings, saves, HD pack, logs and reports in user-data/
 * beside it instead of the per-user folder (SDL's pref path). PC, Mac and
 * Linux; the Switch keeps everything in sdmc:/switch/gdl/ already.
 *
 * GDL_USER_DIR wins over it, and a headless run never uses it, so tests
 * and reference runs keep their own folders. GDL_GAME_DIR stands in for the
 * game's folder (tests). The updater only ever replaces its own named
 * files, so portable.txt and user-data/ are never touched by an update. */
#ifndef GDL_PORTABLE_H
#define GDL_PORTABLE_H

#include <stddef.h>

#define GDL_PORTABLE_MARKER "portable.txt"
#define GDL_PORTABLE_FOLDER "user-data"

/* The game's folder, forward slashes, no trailing one; 0 when unknown. */
int gdl_portable_game_dir(char *out, size_t n);
/* 1 with the portable user folder in out (made if missing) when
 * portable.txt is in the game's folder; else 0. Ignores GDL_USER_DIR and
 * headless runs: callers check those first. */
int gdl_portable_dir(char *out, size_t n);

#endif
