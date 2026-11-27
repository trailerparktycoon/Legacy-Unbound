/* Disc structs with Xbox and host layouts (tools/scripts/gen_layouts.py
 * writes the tables; src/game/model_expand.c uses them). */
#ifndef GDL_GAME_LAYOUTS_H
#define GDL_GAME_LAYOUTS_H

#include <stddef.h>
#include <stdint.h>

#define GDL_FIELD_RAW 0 /* the same bytes in both layouts */
#define GDL_FIELD_PTR 1 /* a 4-byte offset on the disc, an 8-byte pointer here */

typedef struct GdlField {
    const char *name;
    uint32_t xoff, xsize; /* in the Xbox layout */
    size_t hoff;          /* in the host layout */
    uint32_t count;       /* pointers, for GDL_FIELD_PTR */
    int kind;
} GdlField;

typedef struct GdlLayout {
    const char *name;
    uint32_t xsize;       /* the struct's Xbox size */
    size_t hsize;         /* sizeof on the host */
    unsigned nfields;
    const GdlField *fields;
} GdlLayout;

/* Copies one struct from Xbox layout (src) to host layout (dst). Raw fields
 * keep their bytes; each 4-byte pointer field is widened to an 8-byte value
 * holding the same number (an offset, for the caller to rebase). */
void gdl_layout_expand(const GdlLayout *l, const void *src, void *dst);

#endif
