/* code\game\attract.c, a run: new_attract_mode to init_credits
 * (0x16D40-0x17420). The file's .bss stays in asm (main.c reads InFlyBy as
 * lbl_001335A4), so its statics are the lbl_ names in game/attract.h; the
 * XBE puts them 8 bytes lower than the PDB's offsets from cred_model on
 * (4 from cur_screen2d_scrolltex). new_attract_mode takes its mode in eax;
 * statics.txt exports it for attract_4.c and the asm. attract_advance and
 * do_check_mc are static in the PDB, global here: their callers are in
 * other units. */

#include "shared/gdl_static.h"
#include "game/attract.h"

GDL_STATIC void new_attract_mode(enum e_mode new_mode, int wave)
{
    attract_mode = new_mode;
    game_mode = new_mode;
    paused = 0;
    skip_wave = 0;
    ExitState = 0;
    lbl_00BCD840 = 0;
    lbl_00BEDBDC = 0;
    attract_timer = 0;
    bongs = 0;
    timer3 = 0;
    text_clear();
    InitErrors(2, -1);
    ResetModels(wave, 0, preload_model);
    loading_model = -1;
    loading_wave = -1;
    preload_wave = -1;
    preload_model = -1;
    DBG(lbl_001172A0);
    init_moving_objects(1);
}

int attract_advance(int nostart)
{
    int res = 0;

    if (AuxLevels & 4)
        return 0;
    if (SPF > 0.0 && Time > 0.5) {
        if (any(0xFF00000)) {
            res = 2;
            start_game = 1;
        } else if (!nostart) {
            res = start_no_assignment();
            if (res)
                start_game = 1;
        }
    }
    return res;
}

void reset_attract_mode(void)
{
    attract_count = 0;
    attract_idx = 0;
    attract_mode = 0;
    attract_audio_flag = 0;
    loading_model = -1;
    loading_wave = -1;
    preload_wave = -1;
    preload_model = -1;
    attract_movie_idx = -1;
}

int ExitAttract(void)
{
    attract_done = 2;
    if (!LoadGauntWorldDone(0, 1))
        return 0;
    AudioStreamStop();
    loading_model = -1;
    loading_wave = -1;
    preload_wave = -1;
    preload_model = -1;
    SetMaxFPS(30);
    return 1;
}

int init_movie(int level, int table)
{
    if (lbl_00136248) {
        attract_done = 1;
        return -1;
    }
    loading_model = -1;
    loading_wave = -1;
    preload_wave = -1;
    preload_model = -1;
    fail_movie_show = 0;
    movie_table = table;
    init_movie_state = 1;
    new_attract_mode(attract_mode, -1);
    AllocMBMem();
    attract_movie_name = attract_movies[table][attract_movie_idx];
    if (!attract_movie_name)
        attract_movie_name = attract_movies[table][0];
    attract_done = 0;
    init_movie_state = 10;
    PlayVQMovie(attract_movie_name);
    init_movie_state = 99;
    attract_done = 1;
    return 1;
}

void init_flyby(void)
{
    if (!sFBWatchInit) {
        sFBWatchInit = 1;
        FlyByTotalTime = 0;
    }
    lbl_00BEDBD0 = 0;
    new_attract_mode(MA_FLYBY, attract_wave);
    AllocMBMem();
    GauntWorldInit();
    InitCamera(0);
    logo_blit = MBOX_NewBlit(lbl_00117298, 0x170, -0x130);
    if (AuxLevels & 4)
        AuxEdges |= 4;
    attract_audio_flag = 0;
    attract_done = 0;
}

int init_screen2d(int level, int table)
{
    char tbuf[32];
    int i;

    loading_model = -1;
    loading_wave = -1;
    preload_wave = -1;
    preload_model = -1;
    new_attract_mode(MA_SCREEN2D, -2);
    MBOX_NewObject(lbl_00117858, unitmat, 0, 0);
    if (table == 0) {
        did_mc_check = 1;
        cur_screen2d_scrolltex = MBOX_NewBlit(lbl_00117864, 0, 0);
        MBBlitSetHide(cur_screen2d_scrolltex, 1);
    } else {
        loading_model = LoadGauntWorldStart(level);
        cur_screen2d_scrolltex = 0;
    }
    cur_screen2d_idx = attract_movie_idx;
    cur_screen2d_table = table;
    screen2dmodel = LoadModel(screen_list[table][cur_screen2d_idx].model, 0, 0, -1);
    if (screen_list[table][cur_screen2d_idx].font >= 0)
        FontInitSpecial(lbl_00117870, 8);
    for (i = 0; i < 4; i++) {
        sprintf(tbuf, lbl_00117878, screen_list[table][cur_screen2d_idx].blitname, i);
        screen2dblit[i] = MBOX_NewBlit(tbuf, screenblitxy[i][0], screenblitxy[i][1]);
    }
    attract_audio_flag = 1;
    if (screen_list[table][cur_screen2d_idx].stream[0])
        AudioStreamStart(screen_list[table][cur_screen2d_idx].stream,
                         screen_list[table][cur_screen2d_idx].streamarg);
    attract_done = 0;
    screen2dtimeleft = screen_list[table][cur_screen2d_idx].time;
    screen2dloaddelay = 0;
    screen2dloaddone = 0;
    screen2dtime = 0;
    screen2d_slot = 0;
    screen2d_port = 0;
    screen2d_vmu_state = -1;
    screen2d_vmu_ok = 0;
    screen2d_timer = 0;
    AllocMBMem();
    return loading_model;
}

void do_check_mc(void)
{
    struct str43 pNotEnoughSpaceMsg;
    struct str18 pContinueChoice;
    struct str11 pDashChoice;
    char *pContinueOrDashBoardChoice[2];
    struct launch_dashboard launchData;
    int blocks;

    screen2d_slot = 0;
    screen2d_port = 0;
    blocks = XBOX_VerifySavePossible();
    if (blocks == 0) {
        screen2d_vmu_ok = 1;
        did_mc_check = 2;
        return;
    }
    pNotEnoughSpaceMsg = lbl_00117938;
    pContinueChoice = lbl_0011797C;
    pDashChoice = lbl_00117994;
    pContinueOrDashBoardChoice[0] = pContinueChoice.c;
    pContinueOrDashBoardChoice[1] = pDashChoice.c;
    DisableSaveLoad();
    if (XBOX_GetUserDialogResponse(pNotEnoughSpaceMsg.c, pContinueOrDashBoardChoice, 2) == 1) {
        launchData.dwReason = 2;
        launchData.dwContext = 0;
        launchData.dwParameter1 = 0x55;
        launchData.dwParameter2 = blocks;
        XLaunchNewImageA(0, &launchData);
        did_mc_check = 2;
        return;
    }
    did_mc_check = 2;
    screen2d_vmu_ok = 0;
}

void init_credits(void)
{
    char tbuf[32];
    int i;

    SetMaxFPS(30);
    credits_scroll = 0;
    loading_model = -1;
    loading_wave = -1;
    preload_wave = -1;
    preload_model = -1;
    new_attract_mode(MA_CREDITS, -1);
    MBOX_NewObject(lbl_00117A1C, unitmat, 0, 0);
    LoadGauntWorldStart(-1);
    cred_model = LoadModel(lbl_00117A28, 0, 1, -1);
    FontInitSpecial(lbl_00117A30, 8);
    AudioStopAll();
    attract_done = 0;
    for (i = 0; i < 4; i++) {
        sprintf(tbuf, lbl_00117A38, i);
        screen2dblit[i] = MBOX_NewBlit(tbuf, screenblitxy[i][0], screenblitxy[i][1]);
    }
    AudioStreamStart(lbl_00117A48, 1);
    AllocMBMem();
}

/* init_titlescreen is the attract_4.c unit (0x176B0-0x17870), which includes
 * this file so that its calls to new_attract_mode take the register argument. */
void init_titlescreen(void)
{
    char tbuf[32];
    int i;

    wait_vb(2);
    if (titlescreen_model < 0) {
        EndTower();
        new_attract_mode(MA_TITLESCREEN, -1);
        MBOX_NewObject(lbl_001185E8, unitmat, 0, 0);
        DBG(lbl_001185F4);
        titlescreen_model = LoadModel(lbl_00118608, 0, 1, -1);
    } else {
        new_attract_mode(MA_TITLESCREEN, -3);
    }
    lbl_00BD4BAC = 13;
    lbl_00BD4BA0 = 0;
    LastFinishedWorld = -1;
    LastFinishedLevel = -1;
    TowerCounter = 0;
    lbl_00136A4C = 0;
    InitCamera(1);
    DBG(lbl_00118610);
    AudioStopAll();
    DBG(lbl_00118620);
    AudioSelect(1);
    did_titlesound = 0;
    attract_done = 0;
    titlescreen_timeout = 1800;
    for (i = 0; i < 4; i++) {
        sprintf(tbuf, lbl_00118638, lbl_00118630, i);
        titleblit[i] = MBOX_NewBlit(tbuf, screenblitxy[i][0], screenblitxy[i][1]);
        MBBlitSetZ(titleblit[i], titleblit_z);
    }
    titleglow_texidx = MBOX_FindTexture(lbl_00118640, 0);
    titleglow = MBNewBlit(0, titleglow_texidx, 0xC0, 0, 0x80, 0x80);
    DBG(lbl_0011864C);
    SelectLoadStart();
    DBG(lbl_0011865C);
    AllocMBMem();
    MBWindowSetHang(1.0471976f);
    titleglow_frame = 0;
    titleglow_fade = 30;
    MBBlitSetAlpha(titleglow, 255);
    DBG(lbl_00118668);
}
