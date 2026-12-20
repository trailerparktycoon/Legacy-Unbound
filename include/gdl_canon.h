/* Canonical game images (src/game/canon.c, docs/livecopy.md). */
#ifndef GDL_CANON_H
#define GDL_CANON_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The symbol table's anchor (tools/scripts/canon_syms.py). */
void gdl_canon_anchor(void);
/* The image of the game now (a gameplay frame's end) into *out
 * (malloc'd); its length, 0 when it can't be made (no symbol table). */
size_t gdl_canon_image(uint64_t frame, unsigned char **out);
/* A 64-bit hash of bytes, the same on every platform: the live copy's
 * page and image hashes (net.c). */
uint64_t gdl_canon_hash(const void *p, size_t n);
/* A live copy (docs/livecopy.md): the console copied to's digest of its
 * image; the host's delta of its image against it (and the hash the
 * image made from it has); the host's image made from the delta and the
 * own image. Each 0 when it can't. */
size_t gdl_canon_digest(const void *img, size_t len, unsigned char **out);
size_t gdl_canon_delta(const void *img, size_t len, const void *digest, size_t dlen, unsigned char **out,
                       uint64_t *expect);
size_t gdl_canon_apply(const void *own, size_t olen, const void *delta, size_t dlen, unsigned char **out);
/* Puts an image (from this build or another) back; 0 on success. */
int gdl_canon_restore(const void *buf, size_t len);
/* The frame end's hook (entry.c): GDL_CANON_DUMP, GDL_CANON_ROUNDTRIP. */
void gdl_canon_frame(uint64_t frame);

#ifdef __cplusplus
}
#endif

#endif
