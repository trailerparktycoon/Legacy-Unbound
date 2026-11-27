/* The decomp's data tables filled from the player's XBE (datarun.c,
 * GDL_DATA_AT_RUNTIME, docs/data-at-runtime.md). */
#ifndef GDL_GAME_DATARUN_H
#define GDL_GAME_DATARUN_H

#include "gdl_xbe.h"

/* Runs every data unit's fill function against x (the XBE whose SHA-1
 * datafill.c checked). A build with GDL_DATA_AT_RUNTIME stores the values;
 * a normal one does nothing, or with GDL_DATA_VERIFY=1 checks every value
 * against the compiled one and exits (0 when all match). 0 on success, -1
 * when a value couldn't be read or doesn't fit its slot. */
int gdl_datarun_fill(const GdlXbe *x);

#endif
