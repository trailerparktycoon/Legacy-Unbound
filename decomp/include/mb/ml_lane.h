/* Shared declarations for the code\mb mb_* and ml_* files. */
#ifndef MB_ML_LANE_H
#define MB_ML_LANE_H

#include "shared/fakelib.h"

/* Errorf (ml_error.c) is empty in the retail build, and /OPT:ICF folded it
 * with every other empty function into the one copy that symbols.txt calls
 * AudioEndGame (see shared/fakelib.h). Callers name the surviving copy.
 * MB_EMPTY_FN stands for a call to another such folded empty function
 * whose original name is not known. */
#define Errorf ((void (*)())AudioEndGame)
#define MB_EMPTY_FN ((void (*)())AudioEndGame)

void FatalErrorC(const char *str, unsigned int color);

#endif
