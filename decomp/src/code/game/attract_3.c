/* code\game\attract.c, a run: do_flyby to do_titlescreen
 * (0x17C80-0x18430). */

#include "game/attract.h"

void do_flyby(void)
{
    int hold = 0;
    int k;

    if (paused)
        return;
    if (newcam_mode || (lbl_00BEAD80 & 0x300000))
        hold = 1;
    if (!hold)
        attract_timer += vb_elapsed;
    if (attract_done) {
        FlyByTotalTime += GetTickCount() - FlyByStartTime;
        FlyFrameRate = (float)FlyByFrameCounter / ((float)FlyByTotalTime * 0.001f);
        InFlyBy = 0;
        FlyByStartTime = 0;
        AudioStopAll();
        init_targets();
        if (logo_blit) {
            MBRemoveBlit(logo_blit);
            logo_blit = 0;
        }
        init_attract_mode(-1);
        return;
    }
    if (!hold && ((lbl_00BEDBDC > 30 && !(AuxLevels & 4)) || attract_timer > 3600))
        attract_done = 1;
    if (attract_timer > 60)
        attract_advance(0);
    ProcessEffects();
    k = MBGetTexMipK();
    if (lbl_00BEAF50[1] & 0x400000) {
        k += 4;
        DBG(lbl_00117448, k);
        MBSetTexMipK(k);
    }
    if (lbl_00BEAF50[1] & 0x800000) {
        k -= 4;
        DBG(lbl_00117458, k);
        MBSetTexMipK(k);
    }
    if (!attract_done)
        DrawGlowText(-256, 320, 1.0f, lbl_00117468);
}

void do_screen2d(void)
{
    if (screen2d_timer > 0)
        screen2d_timer -= vb_elapsed_ctl;
    if (screen2d_timer < 0)
        screen2d_timer = 0;
    if (!screen2dloaddone) {
        if (screen2dloaddelay)
            screen2dloaddelay--;
        else if (LoadGauntWorldDone(1, 0)) {
            screen2dloaddone = 1;
            preload_model = loading_model;
            preload_wave = loading_wave;
        }
    }
    MBOX_FindTexture(lbl_001179F4, 0);
    screen2dtime += vb_elapsed;
    if (attract_done && screen2dloaddone && !start_game) {
        init_attract_mode(-1);
        InFlyBy = 1;
        return;
    }
    screen2dtimeleft -= vb_elapsed;
    if (!attract_done && !paused && !(AuxLevels & 4) && screen2dloaddone && screen2dtimeleft <= 0)
        attract_done = 1;
    attract_advance(0);
    if (start_game)
        DrawGlowTextMLines(-0x1A0, -0x140, 1.0f, lbl_00117A04);
    else if (!attract_done)
        DrawGlowTextMLines(-0x1B0, -0x140, 1.0f, lbl_00117A10);
}

void do_credits(void)
{
    int done = 0;
    int font = low_res ? 0x200 : 1;

    if (attract_done) {
        AudioStreamStop();
        did_show_version = 1;
        init_attract_mode(-1);
        return;
    }
    if (any_level(0x400000) && any_level(0x800000))
        DrawText(0x124, 0x154, font, 0xFFFF80, lbl_001185D4, lbl_0012BAE8);
    if (!paused) {
        done = scroll_credits();
        attract_timer += vb_elapsed;
    }
    if (AudioStillLoading(100000))
        done = -1;
    if (!attract_done && !paused && !(AuxLevels & 4) && done >= 0
        && (attract_timer >= 5400 || done))
        attract_done = 1;
    attract_advance(0);
}

void do_titlescreen(void)
{
    int alldone = 1;
    int p;
    int r;
    int a;
    int i;

    if (attract_done) {
        TitleMenuEnd();
        AudioStopAll();
        init_attract_mode(-1);
        controls_poll_mtap = 0;
        return;
    }
    if (time_for_mc_check == 1) {
        do_check_mc();
        if (did_mc_check != 2)
            return;
        TitleMenuInit(menu_firstactive);
        time_for_mc_check = 2;
    }
    titleglow_frame += vb_elapsed_ctl;
    controls_poll_mtap = 1;
    MBBlitSetTex(titleglow, titleglow_texidx, (titleglow_frame >> 2) % 10);
    if (titleglow_frame < 60)
        MBBlitSetAlpha(titleglow, 255 - titleglow_frame * 255 / 60);
    for (i = 0; i < 4; i++)
        MBBlitSetZ(titleblit[i], titleblit_z);
    if (!SelectLoadDone())
        alldone = 0;
    if (!LoadGauntWorldDone(1, 0))
        alldone = 0;
    p = controls_first_active_player();
    if (p < 0) {
        new_start(-1);
    } else if (!optmenu_active && !titlemenu_startgame) {
        AudioCursorSelect();
        if (did_mc_check != 2 && time_for_mc_check == 0) {
            time_for_mc_check = 1;
            menu_firstactive = p;
        } else {
            TitleMenuInit(p);
        }
    }
    if (!optmenu_active && !titlemenu_startgame) {
        DrawGlowText(-256, 320, 1.0f, lbl_00118684);
        if ((AuxLevels & 0x10) && (lbl_00BEAEF4 & 0xF000000))
            titlescreen_timeout = 0;
    }
    r = TitleMenu(lbl_00118680);
    if (FireScrollActive() || (optmenu_active != 0 && optmenu_active != 2))
        MBBlitSetHide(titleglow, 1);
    else
        MBBlitSetHide(titleglow, 0);
    if (r == 2) {
        if (!did_titlesound) {
            did_titlesound = 1;
            AudioPlayerStart(p);
        }
        if (titleglow_fade > 0) {
            titleglow_fade -= vb_elapsed_ctl;
            a = 255 - titleglow_fade * 60 / 30;
            if (a < 8) {
                MBBlitSetHide(titleglow, 1);
            } else {
                MBBlitSetAlpha(titleglow, a);
                alldone = 0;
            }
        }
        if (alldone) {
            DrawGlowText(-256, 320, 1.0f, lbl_00118690);
            TitleMenuEnd();
            GauntInitWorldData();
            controls_poll_mtap = 0;
            init_player_select(0);
            HintMenu(-1);
            return;
        }
        DrawGlowText(-256, 320, 1.0f, lbl_0011869C);
        return;
    }
    if (r == 1) {
        titlescreen_timeout = 1800;
        return;
    }
    if (!optmenu_active || optmenu_active == 2)
        titlescreen_timeout -= vb_elapsed_ctl;
    if (!alldone)
        return;
    if (titlescreen_timeout < 30)
        MBBlitSetAlpha(titleglow, 255 - titlescreen_timeout * 255 / 30);
    else
        MBBlitSetAlpha(titleglow, 0);
    if (titlescreen_timeout > 0)
        return;
    MBBlitSetAlpha(titleglow, 255);
    attract_done = 1;
    controls_poll_mtap = 0;
    TitleMenuEnd();
    AudioStopAll();
    EndTower();
}

#if 0
/* Drafts, not matching yet (docs/matching.md, Parked). */
int init_attract_mode(int mode)
{
    int curattractidx;
    int res = 0;
    int again;
    unsigned int i;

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

#endif
