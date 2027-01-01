/* Stands in for the decomp's shared/player.h (see gamedefs.h here). */
#ifndef GDL_TESTS_FAKE_PLAYER_H
#define GDL_TESTS_FAKE_PLAYER_H

#include "shared/gamedefs.h"

struct player {
    int state;
    struct OBJGRP objgrp;
};

extern struct player players[4];

#endif
