/* code\game\gamemain.c, game_main (0x48620-0x48E40): the per-frame game
 * loop, a file static main.c's GauntletMain calls, global here. */
#define LoadGauntWorldDone LoadGauntWorldDone_void
#include "game/gamemain.h"
#include "game/camera.h"
#undef LoadGauntWorldDone
#include "shared/player.h"
#include "shared/fakelib.h"
#include "shared/gamedefs.h"

#define printf ((void (*)())AudioEndGame)

/* gamemain.c file statics (PDB .data 0x7470 and 0x7474 + 0x1162A8). */
#define game_preload_model lbl_0011D718
#define game_preload_wave lbl_0011D71C
extern int game_preload_model;
extern int game_preload_wave;

/* Communal globals with no name yet: a tower flag (menu.c), the level
 * within the world, a player-info flag word and the thermometer's screen
 * and player positions. */
extern int lbl_00BCDC00;
extern int PrevLevel;
#define lbl_00BD4D4C (Options.skip)     /* Options.skip (0xBD4D4C) */
extern int lbl_00BACAC0;
extern float lbl_00BD4870[];
/* Camera 0's fields, which the original reaches by their own addresses:
 * through the slots, so other builds, where they aren't separate objects and
 * struct CAMERA is bigger, reach the same fields. */
extern struct CAMERA lbl_00BEB5E0[NUM_CAMERAS];   /* the camera slots */
#define lbl_00BEB70C (lbl_00BEB5E0[0].attn)
/* Strings in gamemain.obj's .data. */
extern char lbl_0011D77C[];
extern char lbl_0011D788[];
extern char lbl_0011D798[];
extern char lbl_0011D7A8[];

/* game_main's static local prefs_initted. */
extern unsigned char prefs_initted_001354D8;

extern int game_mode;
extern int old_game_mode;
extern int quit_game;
extern int start_game;
extern int active_players;
extern int optmenu_active;
extern int stage_playtime;
extern int PrevWorld;
extern unsigned __int64 AuxLevels;

int OptionsDone(void);
void abort_player(int pnum);
int assigned_controller(int pnum);
void assign_controller(int pnum);
int LoadGauntWorldDone(int a, int b);
int MBOX_BGLoadModelDone(void);
int FileSystemBusy(void);
void AudioStopAll(void);
void StatCloseAll(void);
void init_targets(void);
void end_all_optmenus(void);
void FireScrollReset(void);
void TriggerCameraEnd(void);
void TowerAbort(void);
void inactivate_player(int pnum);
int ResetModels(int wave, int loadplayers, int preload_model);
int init_attract_mode(int mode);
void AudioUnshrink(void);
int do_players(void);
int do_player_select(void);
void init_next_level(void);
int do_mapscreen(int comeback);
int init_mapscreen(int a, int b);
int init_gamemovie(int movie);
int do_gamemovie(void);
void init_shop(int a);
int do_shop(void);
void BGMusicUpdate(void);
void SetPlayerWindows(int hide);
void do_auto_exit(void);
void do_wave_timer(void);
void modify_thermometer(float *spos, float *ppos);
void StartCompass(void);
int check_active_players(void);
void init_player_select(int a);
void world_update(void);
void do_items(void);
void do_enemies(void);
void enemy_update(void);
int AudioStillPlaying(int a);
void AudioExitAnim(int a, void *b);
void PlayersSetWaveFinished(int world, int level);
void ProcessEffects(void);
void do_show_path(void);
void init_over(void);
void do_over(void);
void InitPreferences(void);
void do_screen2d(void);
int do_movie(void);
void do_titlescreen(void);
void do_flyby(void);
void do_credits(void);
int new_start(int p);
int ExitAttract(void);
void init_titlescreen(void);
int MainMenu(void);

void game_main(void)
{
    int comeback;
    int wave;
    int next;
    int allend;
    int level;
    int i;

    frame_main++;
    if (game_mode & 0x4000)
        CheckSoftReset();
    if (quit_game && OptionsDone()) {
        quit_game = 0;
        init_over();
    }
    if (lbl_00BCDC00) {
        if (game_mode == 0x4010 && CurWorld != 13) {
            if (OptionsDone()) {
                for (i = 0; i < 4; i++)
                    abort_player(i);
            }
        } else {
            lbl_00BCDC00 = 0;
        }
    }
    if ((game_mode & 0x8000) && (AuxLevels & 4) && !assigned_controller(0))
        assign_controller(0);
    if (menu_on && game_mode != 0x400e) {
        while (!LoadGauntWorldDone(0, 1))
            DefunctThreads(-1);
        while (!MBOX_BGLoadModelDone())
            DefunctThreads(-1);
        while (FileSystemBusy())
            DefunctThreads(-1);
        while (AudioStillLoading(10))
            DefunctThreads(-1);
        while (FileSystemBusy())
            DefunctThreads(-1);
        printf(lbl_0011D77C);
        BGMusicStop();
        AudioStopAll();
        printf(lbl_0011D788);
        PlayerWindowsHidden = 0;
        AudioEndGame();
        StatCloseAll();
        init_targets();
        menu_on = 0;
        optmenu_active = 0;
        end_all_optmenus();
        FireScrollReset();
        TriggerCameraEnd();
        TowerAbort();
        for (i = 0; i < 4; i++)
            inactivate_player(i);
        printf(lbl_0011D798);
        ResetModels(-1, 0, -1);
        printf(lbl_0011D7A8);
        tower_model = -1;
        select_model = -1;
        titlescreen_model = -1;
        BGMusicStop();
        LastFinishedWorld = -1;
        LastFinishedLevel = -1;
        while (!MBOX_BGLoadModelDone())
            ;
        init_attract_mode(0x8009);
    }
    if (skip_wave >= 13 && skip_wave < 0x10000)
        comeback = 1;
    else
        comeback = 0;
    SetPlayerVars();
    if (EnemyShrink > OldEnemyShrink && game_mode == 0x4010)
        AudioUnshrink();

    switch (game_mode) {
    case 0x400b:
        if (!(lbl_00BD4D4C & 1))
            WritePlayerInfo(-1);
        if (paused)
            return;
        do_players();
        if (game_mode == 0x8009)
            return;
        if (!do_player_select())
            return;
        if (AudioStillLoading(100000))
            return;
        init_next_level();
        return;
    case 0x400f:
        WritePlayerInfo(-1);
        if (!do_mapscreen(comeback) || AudioStillLoading(100000)) {
            do_players();
            return;
        }
        LoadWorldData(game_preload_wave);
        if (init_gamemovie(comeback))
            return;
        init_next_level();
        return;
    case 0x400e:
        i = do_gamemovie();
        if (i == 2) {
            init_shop(0);
            return;
        }
        if (!i)
            return;
        init_next_level();
        return;
    case 0x400c:
        game_mode = 0x4010;
        WritePlayerInfo(-1);
        BGMusicUpdate();
        if (!paused && CurWorld != 12)
            stage_playtime += vb_elapsed;
        SetPlayerWindows(0);
        return;
    case 0x4010:
        did_action = 0;
        do_auto_exit();
        do_wave_timer();
        modify_thermometer(lbl_00BD4870, lbl_00BEB70C);
        if (!start_of_stage)
            StartCompass();
        if (CurWorld == 13 && !optmenu_active && !start_of_stage && check_active_players()) {
            init_player_select(1);
            return;
        }
        BGMusicUpdate();
        if (!paused && CurWorld != 12)
            stage_playtime += vb_elapsed;
        if (!active_players) {
            init_over();
            return;
        }
        world_update();
        do_items();
        do_enemies();
        enemy_update();
        if (!do_players() || AudioStillPlaying(1)) {
            ProcessEffects();
            do_show_path();
            return;
        }
        wave = PrevWorld << 8 | PrevLevel & 0xff;
        if (!active_players) {
            init_over();
            return;
        }
        AudioExitAnim(2, 0);
        if (wave == TowerWave) {
            EndTower();
            LoadWorldData(game_preload_wave = next_world());
            game_preload_model = init_mapscreen(0x78, 0);
            return;
        }
        if (skip_wave >= 13 && skip_wave < 0x10000)
            comeback = 1;
        else
            comeback = 0;
        next = -1;
        allend = 1;
        for (i = 0; i < 4; i++) {
            if (players[i].state && players[i].state != 11)
                allend = 0;
        }
        if (allend) {
            next = TowerWave;
        } else {
            if (comeback) {
                next = recorded_wave;
            } else if (!lbl_00BCDC00) {
                if (!skip_wave || skip_wave == 12) {
                    if (BossType == 0x2c) {
                        init_gamemovie(BossType);
                        game_wave = TowerWave;
                        next = -2;
                    } else if (BossType == 0x2b) {
                        init_gamemovie(BossType);
                        game_wave = TowerWave;
                        next = -2;
                    } else if (PrevWorld == 12) {
                        next = wave + 1;
                    } else {
                        level = PrevLevel;
                        if (PrevWorld == 5) {
                            if (!level)
                                next = wave + 1;
                            else
                                next = TowerWave;
                        } else if (PrevWorld == 6) {
                            if (!level)
                                next = wave + 1;
                            else
                                next = TowerWave;
                        } else {
                            next = TowerWave;
                        }
                    }
                }
            } else {
                next = TowerWave;
            }
            PlayersSetWaveFinished(PrevWorld, PrevLevel);
        }
        if (next == -2)
            return;
        if (next == TowerWave) {
            init_shop(0);
            return;
        }
        if (next >= 0) {
            game_preload_wave = next;
            LoadWorldData(next);
        } else {
            game_preload_wave = game_wave;
        }
        game_preload_model = init_mapscreen(0x78, comeback);
        return;
    case 0x4012:
        i = do_shop();
        if (!i) {
            do_players();
            return;
        }
        if (i == 2 && !lbl_00BACAC0) {
            init_player_select(2);
            return;
        }
        init_next_level();
        return;
    case 0x4014:
        world_update();
        do_items();
        do_enemies();
        do_players();
        do_over();
        return;
    case 0x4016:
        if (do_stats_display()) {
            init_gamemovie(0x2c);
            return;
        }
        do_players();
        return;
    case 0x8000:
    case 0x8001:
    case 0x8002:
    case 0x8003:
    case 0x8004:
    case 0x8005:
    case 0x8006:
    case 0x8007:
    case 0x8008:
    case 0x8009:
        switch (game_mode) {
        case 0x8004:
        case 0x8005:
            if (!prefs_initted_001354D8) {
                prefs_initted_001354D8 = 1;
                InitPreferences();
            }
            do_screen2d();
            break;
        case 0x8001:
        case 0x8002:
            if (do_movie() == 2)
                init_attract_mode(0x8009);
            break;
        case 0x8009:
            do_titlescreen();
            break;
        case 0x8003:
        case 0x8006:
        case 0x8008:
            world_update();
            do_items();
            do_enemies();
            enemy_update();
            do_flyby();
            break;
        default:
            do_credits();
            break;
        }
        if (game_mode != 0x8009 && game_mode != 0x400b) {
            next = new_start(-1);
            if (((game_mode & 0x8000) && (AuxLevels & 4) && assigned_controller(0)) || next)
                start_game = 1;
        }
        if (start_game && ExitAttract()) {
            start_game = 0;
            init_titlescreen();
        }
        return;
    case 0x800a:
        if (MainMenu() == 2)
            game_mode = old_game_mode;
        return;
    }
}
