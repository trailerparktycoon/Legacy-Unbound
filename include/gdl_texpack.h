/* HD texture packs (docs/hd-textures.md): the game's textures, upscaled
 * from the player's own disc by the launcher, in one file the renderer
 * reads. Nothing here holds game data; a pack is built on the player's PC.
 *
 * A texture is found by its key: FNV-1a 64 over its width and height (two
 * little-endian uint32) and its top level as RGBA8, as the renderer decodes
 * it. The launcher computes the same key from the disc, so a pack needs no
 * names or addresses from the game.
 *
 * The file, little-endian:
 *   header  GdlTexPackHeader (32 bytes)
 *   data    each texture's levels, largest first, back to back
 *   index   count GdlTexPackEntry (32 bytes each), sorted by key */
#ifndef GDL_TEXPACK_H
#define GDL_TEXPACK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDL_TEXPACK_MAGIC "GDLHDTX1"
#define GDL_TEXPACK_VERSION 1
#define GDL_TEXPACK_FILE "hd-textures.gtp"

/* No texture in a pack is wider or taller: a reader takes a bigger one for
 * damage. */
#define GDL_TEXPACK_MAX_SIZE 16384

enum { GDL_TEXPACK_RGBA8 = 0, GDL_TEXPACK_BC7 = 1 };

typedef struct GdlTexPackHeader {
    char magic[8];         /* GDL_TEXPACK_MAGIC */
    uint32_t version;      /* GDL_TEXPACK_VERSION */
    uint32_t count;        /* index entries */
    uint32_t scale;        /* 2 or 4: the pack's size against the game's */
    uint32_t flags;        /* 0 */
    uint64_t index_offset; /* from the start of the file */
} GdlTexPackHeader;

typedef struct GdlTexPackEntry {
    uint64_t key;
    uint16_t width, height; /* the top level */
    uint8_t levels;         /* down to 1x1 */
    uint8_t format;         /* GDL_TEXPACK_BC7 or GDL_TEXPACK_RGBA8 */
    uint8_t opaque;         /* every alpha 255 */
    uint8_t reserved0;
    uint64_t offset;        /* the top level's first byte */
    uint32_t size;          /* every level */
    uint32_t reserved1;
} GdlTexPackEntry;

#define GDL_TEXPACK_FNV_INIT 0xCBF29CE484222325ull

/* FNV-1a 64 over bytes, chained from h. */
uint64_t gdl_texpack_fnv(uint64_t h, const void *data, size_t n);
/* A texture's key from its top level (w x h RGBA8, rows packed). */
uint64_t gdl_texpack_key(const void *rgba, int w, int h);
/* One level's size in bytes. */
uint32_t gdl_texpack_level_size(int format, int w, int h);
/* Every level of a w x h texture, down to 1x1. */
int gdl_texpack_level_count(int w, int h);

/* A pack's header and its size in bytes, without its index: 0, or -1 (no
 * file, not a pack, another version, cut short). */
int gdl_texpack_info(const char *path, GdlTexPackHeader *h, uint64_t *bytes);

typedef struct GdlTexPack GdlTexPack;

/* Opens a pack, or NULL (missing, not a pack, another version, cut short).
 * The index is read into memory; the levels stay on disk until read. An
 * entry that makes no sense (its size, levels, format or place in the file)
 * is left out, so every entry the functions below give can be read into
 * e->size bytes and uploaded as it says. */
GdlTexPack *gdl_texpack_open(const char *path);
void gdl_texpack_close(GdlTexPack *p);
/* The header, its count being the entries that can be used. */
const GdlTexPackHeader *gdl_texpack_header(const GdlTexPack *p);
/* How many entries were left out. */
uint32_t gdl_texpack_left_out(const GdlTexPack *p);
const GdlTexPackEntry *gdl_texpack_find(const GdlTexPack *p, uint64_t key);
/* The i'th entry in key order, or NULL past the end. */
const GdlTexPackEntry *gdl_texpack_entry_at(const GdlTexPack *p, uint32_t i);
/* Reads every level of e into buf (e->size bytes). 0 on success. */
int gdl_texpack_read(GdlTexPack *p, const GdlTexPackEntry *e, void *buf);

/* BC7 blocks of a w x h level to RGBA8 (for GPUs without BC7). */
void gdl_texpack_bc7_to_rgba(const void *blocks, int w, int h, void *rgba);

#ifdef __cplusplus
}
#endif

#endif
