/* The game's data from the player's XBE on the Switch (datafill.c).
 *
 * gdl_game's C refers to data the decomp has no C for yet (strings, tables,
 * initialised pointers). switch_stubs.py gives each one a zeroed stub and
 * lists every game symbol the link has by Xbox address (datafill_table.c,
 * generated: addresses and names only). At start-up datafill.c copies each
 * stub's bytes from the XBE and turns the 32-bit addresses in pointer-typed
 * stubs into host pointers. */
#ifndef GDL_GAME_DATAFILL_H
#define GDL_GAME_DATAFILL_H

#include <stdint.h>

#include "layouts.h"

/* kind: what a row is. Stubs are filled; the rest are pointer targets. */
#define GDL_DATA_RAW 0       /* the Xbox bytes as they are */
#define GDL_DATA_PTR 1       /* one Xbox pointer, as an 8-byte host pointer */
#define GDL_DATA_PTRARRAY 2  /* count Xbox pointers, as 8-byte host pointers */
#define GDL_DATA_STRUCT 3    /* count structs, field by field into the host layout */
#define GDL_DATA_CODE 8      /* a function the link has */
#define GDL_DATA_CDATA 9     /* data the decomp's C defines */
#define GDL_DATA_FLAGGED 0x10 /* a stub whose type may hide pointers: listed */

typedef struct GdlDataSym {
    uint32_t va;    /* the Xbox address */
    uint32_t size;  /* its Xbox size in bytes */
    uint8_t kind;
    uint32_t count; /* pointers, for PTR and PTRARRAY; elements, for STRUCT */
    void *host;
    const char *name;
    const GdlLayout *layout; /* for STRUCT (datafill_layouts.c, generated) */
} GdlDataSym;

extern const GdlDataSym gdl_data_syms[]; /* sorted by va */
extern const unsigned gdl_data_nsyms;
extern const char gdl_data_sha1[];       /* the XBE the decomp was made from */

/* Fills every stub from the XBE (GDL_XBE, else the disc's default.xbe).
 * 0 on success; -1 when the XBE is missing or isn't that one. */
int gdl_game_data_fill(void);
int gdl_game_data_ok(void);

#endif
