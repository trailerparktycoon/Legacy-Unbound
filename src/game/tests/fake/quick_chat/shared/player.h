/* For tests without the decomp: what src/game's quick_chat.c reads of a
 * player. The game's own is the decomp's include/shared/player.h. */
#ifndef FAKE_SHARED_PLAYER_H
#define FAKE_SHARED_PLAYER_H

struct P_SAVE {
    char name[8]; /* no end when all eight are used */
    char next[8]; /* what follows it in the game's memory */
};

struct player {
    int plyr_color;
    struct P_SAVE save;
};

extern struct player players[4];

#endif
