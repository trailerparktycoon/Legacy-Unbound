/* code\game\worldcol.c: WorldObjCollide, NextGrid and ExitCollisionEarly
 * (0x8DD80-0x8E350) and the file's .bss (0x1382E4-0x138314), from the
 * whole-file source worldcol_all.h. PointLineColl and CreateMat3Norm are in
 * worldcol_2.c, WorldCollide's callers in worldcol_3.c; CTriListCollide and
 * WorldCollide are parked (asm). */
#define WORLDCOL_OWNER
#include "worldcol_all.h"
