/* code\game\attract.c, do_movie (0x17B70-0x17C80). */

#include "game/attract.h"

int do_movie(void)
{
    int i;

    if (lbl_00136248) {
        init_attract_mode(-1);
        return 1;
    }
    if (!paused && !(AuxLevels & 8)) {
        if (!attract_done) {
            attract_done = 1;
            attract_timer += vb_elapsed;
        }
    }
    if (attract_done) {
        game_movie_state = 0x15;
        init_targets();
        if (logo_blit) {
            MBRemoveBlit(logo_blit);
            logo_blit = 0;
        }
        if (attract_done == 1)
            init_attract_mode(-1);
        game_movie_state = 0x1D;
        return 1;
    }
    game_movie_state = 0x1F;
    if (attract_timer > 30)
        attract_advance(0);
    game_movie_state = 0x20;
    for (i = 0; i < 4; i++) {
        if (new_start(i) || (AuxLevels & 4))
            attract_done = 2;
    }
    game_movie_state = 99;
    return 0;
}
