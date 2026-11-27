/* code\game\attract.c: init_attract_mode (0x17870-0x17B70). */

#include "game/attract.h"

int init_attract_mode(int mode)
{
    unsigned int i;
    int again;
    int res = 0;
    int curattractidx;

    if (attract_done == 2)
        return 0;
    FrameCounter = 0;
    controls_remove_active_player(-1);
    AudioReset(force_audio_reset);
    force_audio_reset = 0;
    AudioEndGame();
    ClearErrors();
    if (any_level(0x400000) && any_level(0x800000))
        mode = MA_CREDITS;
    if (mode >= 0) {
        for (i = 0; i < 12; i++) {
            if (attract_tab[i].mode == mode
                && (mode != MA_MOVIE || !fail_movie_show || attract_tab[i].arg == 4)) {
                attract_idx = i;
                break;
            }
        }
        attract_movie_idx = -1;
        attract_count = 0;
    }
    SetMaxFPS(30);
    do {
        again = 0;
        curattractidx = attract_idx;
        attract_idx++;
        attract_mode = attract_tab[curattractidx].mode;
        switch (attract_mode) {
        case MA_CREDITS:
            if (mode < 0 && (attract_count & 0xF) != 0xF)
                again = 1;
            break;
        case MA_TITLESCREEN:
            if (attract_count > 0)
                again = 1;
            break;
        case MA_TITLEMOVIE:
            if (lbl_00136248)
                again = 1;
            if (attract_tab[curattractidx].arg == 4 && !fail_movie_show)
                again = 1;
            break;
        case MA_MOVIE:
            if (lbl_00136248)
                again = 1;
            if (attract_tab[curattractidx].arg == 4 && !fail_movie_show)
                again = 1;
            break;
        case MA_SCREEN2D:
            ValidObj = 0;
            if (!attract_tab[curattractidx].arg && did_mc_check)
                again = 1;
            break;
        }
        if (attract_tab[attract_idx].mode < 0) {
            attract_count++;
            attract_idx = 0;
            if (++attract_movie_idx >= 4)
                attract_movie_idx = 0;
        }
        if (attract_movie_idx < 0)
            attract_movie_idx = 0;
    } while (again);
    if (attract_idx >= 0) {
        switch (attract_tab[attract_idx].mode) {
        case MA_INSTRUCT:
        case MA_DEMO:
        case MA_FLYBY:
            if (menu_on || attract_wave < 0)
                attract_wave = lbl_00BD4D44;
            else if (!(AuxLevels & 0x80))
                attract_wave = NextAttractWave(attract_wave);
            break;
        }
    }
    if (attract_wave < 0)
        attract_wave = lbl_00BD4D44;
    loading_wave = -1;
    switch (attract_mode) {
    case MA_SCREEN2D:
        if (attract_tab[curattractidx].arg)
            loading_wave = attract_wave;
        init_screen2d(loading_wave, attract_tab[curattractidx].arg);
        break;
    case MA_TITLEMOVIE:
    case MA_MOVIE:
        res = init_movie(loading_wave, attract_tab[curattractidx].arg);
        break;
    case MA_INSTRUCT:
    case MA_DEMO:
    case MA_FLYBY:
        if (attract_wave != preload_wave)
            preload_wave = -1;
        init_flyby();
        break;
    case MA_TITLESCREEN:
        init_titlescreen();
        break;
    default:
        init_credits();
        break;
    }
    return res;
}
