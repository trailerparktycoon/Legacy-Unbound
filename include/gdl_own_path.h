/* The folders SDL finds, as this code's own calls take them
 * (src/platform/own_path.c).
 *
 * SDL gives a path in UTF-8. On Windows fopen, stat, _mkdir and the rest
 * read the system's code page, so a folder with a letter outside plain
 * ASCII in its path, as an account's name can be, was another folder there:
 * the settings and saves went nowhere, and the launcher didn't find the
 * game next to it.
 * The code page's own letters are written in it; a path with others goes by
 * its short (8.3) name. A path of plain ASCII, and every path elsewhere,
 * comes out byte for byte as SDL gave it.
 *
 * gdl_disc_shown (gdl_disc_pick.h) is the way back, for the screen and for
 * SDL_OpenURL. */
#ifndef GDL_OWN_PATH_H
#define GDL_OWN_PATH_H

#include <stddef.h>

/* SDL_GetPrefPath("gdl-port", "gdl") and SDL_GetBasePath(), for fopen: to
 * SDL_free, NULL when SDL finds none. */
char *gdl_pref_path(void);
char *gdl_base_path(void);

/* A path in UTF-8 as fopen takes it. 0, or -1 when Windows has no such name
 * for it (out holds it as it was given). */
int gdl_own_path(const char *utf8, char *out, size_t n);

#ifdef _WIN32
#include <wchar.h>

/* For gdl_own_path, and its test: path in code page cp. -1 when it hasn't
 * one of the letters, or writes one with a '\' as its second byte (Japanese
 * and Chinese), which would be read as a folder's end. */
int gdl_own_path_cp(const wchar_t *path, unsigned cp, char *out, size_t n);
/* The folder 0.9.8 made of a path in UTF-8, whose bytes it had read in the
 * system's code page, page, written for a program whose own is cp. The two
 * differ when a manifest or a Windows option makes the program's UTF-8. */
int gdl_misread_path(const char *utf8, unsigned page, unsigned cp, char *out, size_t n);
/* What 0.9.8 and older saved in the misspelled folder from, copied to the
 * right one, to, unless that has a gdl.ini. Nothing is written over or
 * removed. 1 copied, 0 nothing to do, -1 something couldn't be copied: the
 * next call tries that again, and only that. */
int gdl_pref_rescue(const char *from, const char *to);
#endif

#endif
