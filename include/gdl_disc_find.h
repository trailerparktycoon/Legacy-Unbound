/* Finding the player's game files next to the game or the launcher
 * (src/platform/sdl/disc_find.c): the files extracted from their disc in
 * disc/, or their disc image, under any name
 * (gdl_disc_pick.h; gdl.iso is what older versions asked for). Windows and the Xbox ignore case,
 * so a disc copied from either may hold Default.xbe or DEFAULT.XBE; off
 * Windows the name is matched in any case. */
#ifndef GDL_DISC_FIND_H
#define GDL_DISC_FIND_H

#include <stddef.h>

/* dir joined with name in out (no separator added when dir ends in one).
 * 1 when the file opens: as named, or off Windows the folder's entry that
 * matches name in any case, whose path is then in out. 0 when neither. */
int gdl_find_ci(char *out, size_t n, const char *dir, const char *name);

/* The game's own look next to it: base is its folder with the trailing
 * separator (SDL_GetBasePath). 1 with base's disc folder in dir when it
 * holds default.xbe; else 2 with the image's path in image when gdl.iso is
 * there; else 0. */
int gdl_disc_probe(const char *base, char *dir, size_t dir_n, char *image, size_t image_n);

/* 1 when the disc folder dir holds no default.xbe but a VIDEO_TS folder
 * (any case): what a PC's DVD drive shows of an Xbox disc, its video part
 * only, copied by a player who has no disc image. Else 0. */
int gdl_disc_video_only(const char *dir);

/* A Mac app (docs/macos.md): when dir (with or without a trailing
 * separator) is <name>.app/Contents/MacOS (or, on a Mac, Contents/Resources,
 * SDL's base path in a bundle), 1 with the folder holding the
 * app in out, with a trailing separator; the player's files go there,
 * never inside the signed bundle. Else 0. */
int gdl_app_folder(char *out, size_t n, const char *dir);

#endif
