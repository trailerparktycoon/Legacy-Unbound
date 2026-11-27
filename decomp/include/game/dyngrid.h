/* code\game\dyngrid.c: the 64x64 grid of enemies and items (DynGrid, a
 * communal array), shared with src/common/DynGrid.c, which defines it. */
#ifndef GAME_DYNGRID_H
#define GAME_DYNGRID_H

#define DYNGRID_N 64

typedef struct DYNGRID {
    short enemyidx;
    short itemidx;
} DYNGRID;

#endif
