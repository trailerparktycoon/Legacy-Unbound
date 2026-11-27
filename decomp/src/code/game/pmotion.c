/* code\game\pmotion.c (PMOTION.OBJ): _PlayerCheckFloor. PlayerFacePlayer to
 * PlayerCollideWalls before it are pmotion.17.c to pmotion.17c.c. */
#include "shared/player.h"

extern int game_mode;
struct worldcol;
extern struct worldobj *FloorCollide(float *pos, struct worldcol *floorcol, float rad, float topdy,
                                     float botdy, int line, int nocol);

int PlayerCheckFloor(struct player *p)
{
    float y = -(p->hht + 3.0);

    if (game_mode == 0x4010) {
        p->floor_wobj = FloorCollide(p->objgrp.worldmat[3], 0, p->rad, 0, y, 1, 0);
        p->anim_flag |= 1;
    }
    return p->floor_wobj != 0;
}
