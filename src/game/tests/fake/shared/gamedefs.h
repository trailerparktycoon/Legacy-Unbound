/* Stands in for the decomp's shared/gamedefs.h in tests that include a file
 * of src/game which reads the game's structs: only the fields used there, so
 * the test builds without the game's headers. */
#ifndef GDL_TESTS_FAKE_GAMEDEFS_H
#define GDL_TESTS_FAKE_GAMEDEFS_H

struct mbnode;

struct OBJGRP {
    float worldmat[4][4];
    struct mbnode *node;
};

#endif
