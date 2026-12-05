/* The game's textures, read from the player's disc (texpack_disc.c): a
 * folder of the files extracted from it, or its image (gdl.iso). For the
 * launcher's pack builder. */
#ifndef GDL_TEXPACK_DISC_H
#define GDL_TEXPACK_DISC_H

#include <stddef.h>
#include <stdint.h>

/* One texture: its key (gdl_texpack_key), size and top level as RGBA8.
 * dir is the model folder it came from, relative to the disc (LEVELS/levelA1).
 * Returns nonzero to stop the walk. */
typedef int (*TpDiscFn)(void *u, uint64_t key, int w, int h, const unsigned char *rgba, const char *dir);

/* Calls fn once for each distinct texture in every model folder (a folder
 * with OBJECTS.PS2 and TEXTURES.PS2) on the disc, in a fixed order: the
 * same from a folder and from its image. disc is the folder, or the image
 * file. Returns how many it found, or -1 when it has no model folders. */
int tp_disc_walk(const char *disc, TpDiscFn fn, void *u);

/* One model folder's textures (dir as the walk gave it), without
 * de-duplication. Returns the count, or -1 if dir isn't a model folder. */
int tp_disc_folder(const char *disc, const char *dir, TpDiscFn fn, void *u);

/* One model's textures, from the two files' bytes. Same rules as the walk,
 * without de-duplication. Returns the count, or -1 if objs isn't a model. */
int tp_disc_model(const unsigned char *objs, size_t objs_n, const unsigned char *tex, size_t tex_n,
                  TpDiscFn fn, void *u, const char *dir);

#endif
