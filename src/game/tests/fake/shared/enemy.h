/* Stands in for the decomp's shared/enemy.h (see gamedefs.h here). */
#ifndef GDL_TESTS_FAKE_ENEMY_H
#define GDL_TESTS_FAKE_ENEMY_H

#include "shared/gamedefs.h"

struct enemy {
    int kind;
    struct OBJGRP objgrp;
};

extern struct enemy enemies[];
extern int NumEnemies;

#endif
