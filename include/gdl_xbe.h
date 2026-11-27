/* The player's default.xbe at run time: its headers and sections, by game
 * address, for code that needs the game's own bytes (the recompiled C's
 * memory window, src/recomp/rc_x64.c; the decomp C's data on the Switch).
 * src/platform/xbe.c. Nothing of the game is in the port; this reads the
 * player's copy. */
#ifndef GDL_XBE_H
#define GDL_XBE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDL_XBE_MAX_SECTIONS 64

typedef struct GdlXbeSection {
    uint32_t va, vsize;    /* where it loads and how much it spans */
    uint32_t raw, rsize;   /* its bytes in the file; past rsize it's zero */
    char name[16];
} GdlXbeSection;

typedef struct GdlXbe {
    uint8_t *file;         /* the whole file */
    size_t size;
    uint32_t base;         /* the image base (0x10000) */
    uint32_t headers;      /* header bytes, loaded at base */
    uint32_t image;        /* image size from base */
    uint32_t time;         /* the header's time stamp (0x114) */
    uint32_t nsec;
    GdlXbeSection sec[GDL_XBE_MAX_SECTIONS];
    char path[256];        /* the file it came from, for logs */
} GdlXbe;

/* Reads the XBE: path when it's given and opens, else the disc's own
 * D:\default.xbe through the xapi lane (extracted disc or image). 0 on
 * success; -1 no file, -2 not an XBE or a layout out of range. */
int gdl_xbe_open(GdlXbe *x, const char *path);

/* 1 if this is the XBE identified by time stamp and image size (what a
 * build made from the player's XBE records), else 0. */
int gdl_xbe_is(const GdlXbe *x, uint32_t time, uint32_t image);

/* The file bytes behind game addresses [va, va + n): a pointer into
 * x->file, or NULL if any of them lies outside a section's raw bytes
 * (zero-filled tails, gaps, out of range). Headers count as at base. */
const uint8_t *gdl_xbe_at(const GdlXbe *x, uint32_t va, uint32_t n);

/* Copies the headers and every section's raw bytes to dst + va (dst is
 * game address 0), leaving the rest of dst alone. */
void gdl_xbe_load_into(const GdlXbe *x, uint8_t *dst);

void gdl_xbe_close(GdlXbe *x);

#ifdef __cplusplus
}
#endif

#endif /* GDL_XBE_H */
