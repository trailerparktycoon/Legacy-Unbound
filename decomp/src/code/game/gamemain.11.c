/* code\game\gamemain.c, init_next_level (0x482B0-0x48620): a file static
 * game_main calls, global here (symbols_manual.txt names it). */
#include "game/gamemain.h"
#include "shared/player.h"
#include "shared/enemy.h"

/* gamemain.c file statics (PDB .data 0x7470 and 0x7474 + 0x1162A8). */
#define game_preload_model lbl_0011D718
#define game_preload_wave lbl_0011D71C
extern int game_preload_model;
extern int game_preload_wave;

/* Communal globals with no name yet: a tower flag (menu.c), the previous
 * world and the level within the world. */
extern int lbl_00BCDC00;
extern int lbl_00BD4BB0;
extern int lbl_00BD4BC0;
extern int lbl_00BCD840;
extern float restore_pos[4][3];

extern int game_mode;
extern int active_players;
extern int auto_exit_timer;
extern int auto_exit_flag;
extern int someone_wants_to_exit;
extern int show_path_count;
extern int show_path_old;
extern int can_join_flag;
extern int can_join_timer;
extern int stage_playtime;
extern int ExitState;
extern int PrevGameLevel;
extern char *level_data;
extern float unitmat[4][4];

void AudioReset(int force);
void ClearErrors(void);
int ResetModels(int wave, int loadplayers, int preload_model);
void SetScrollLevelMsgList(int sidx, char *leveldesc);
void TowerInit(void);
void GauntWorldInit(void);
void SetupDynGrid(void);
void CreateDynobjGrid(void);
void player_store_in_save(struct player *pp);
void PlayerRestoreState(int pnum);
void PlayerSaveState(int pnum, int flag);
void EnterTower(void);
void InitCamera(int a);
void load_player_geo(int pnum);
void add_target(struct OBJGRP *objgrp);
void LoadPlyrData(int index, int alttype, int doresolve);
void CopyMat3(float (*src)[4], float (*dst)[4]);
void UpdatePlayerWorldMat(struct player *pp, int offsets);
void setup_player_display(int pnum);
void init_game_cam(int skip_initview);
void GetRightPath(void);
void LoadStage(void);
void BGMusicStart(void);
void BGMusicUpdate(void);
void SetPlayerWindows(int hide);
void StdCamInit(int comeback);
void do_items(void);
void do_enemies(void);
void init_wave_timer(void);
void init_thermometer(void);

void init_next_level(void)
{
    int reload;
    int comeback;
    int i;
    struct player *pp;
    struct enemy *ep;

    if (skip_wave >= 13 && skip_wave < 0x10000)
        comeback = 1;
    else
        comeback = 0;
    reload = skip_wave == 2;
    lbl_00BCDC00 = 0;
    AudioReset(0);
    ClearErrors();
    game_mode = 0x400c;
    paused = 0;
    auto_exit_timer = 0;
    auto_exit_flag = 0;
    someone_wants_to_exit = 0;
    show_path_count = 0;
    show_path_old = 0;
    OldEnemyShrink = 1.0f;
    EnemyShrink = 1.0f;
    can_join_flag = 0;
    can_join_timer = 0;
    if (tower_model < 0) {
        next_world();
        if (game_preload_wave != game_wave)
            game_preload_model = -1;
        skip_wave = 0;
        ResetModels(game_wave, 1, game_preload_model);
    } else {
        ResetModels(TowerWave, 1, tower_model);
    }
    AllocMBMem();
    InitLighting(1);
    lbl_00BD4BB0 = CurWorld;
    PrevGameLevel = lbl_00BD4BC0;
    game_preload_model = -1;
    SetScrollLevelMsgList(0, level_data + 8);
    ep = enemies;
    for (i = 0; i < 25; i++, ep++) {
        ep->state = 0;
        ep->objgrp.node = 0;
    }
    TowerInit();
    GauntWorldInit();
    SetupDynGrid();
    CreateDynobjGrid();
    if (CurWorld == 13) {
        pp = players;
        for (i = 0; i < 4; i++, pp++) {
            if (pp->state == 1) {
                player_store_in_save(pp);
            } else if (pp->state == 11) {
                PlayerRestoreState(i);
                pp->state = 1;
            }
        }
        EnterTower();
    }
    if (CurWorld != 12 && !comeback)
        stage_playtime = 0;
    InitCamera(0);
    pp = players;
    for (i = 0; i < 4; i++, pp++) {
        pp->next_level = game_wave;
        pp->objgrp.node = 0;
        pp->atree.root = 0;
        if ((1 << i) & active_players && pp->state != 11) {
            pp->state = 1;
            load_player_geo(i);
            add_target(&pp->objgrp);
            LoadPlyrData(i, pp->alttype, 1);
            if (reload) {
                CopyMat3(unitmat, pp->objgrp.worldmat);
                pp->objgrp.worldmat[3][0] = restore_pos[i][0];
                pp->objgrp.worldmat[3][1] = restore_pos[i][1];
                pp->objgrp.worldmat[3][2] = restore_pos[i][2];
                UpdatePlayerWorldMat(pp, 0);
            }
        }
        setup_player_display(i);
    }
    if (!comeback) {
        for (i = 0; i < 4; i++) {
            if (players[i].state) {
                if (CurWorld == 13)
                    PlayerSaveState(i, 0);
                else if (CurWorld != 12)
                    PlayerSaveState(i, 1);
                if (!players[i].exp) {
                    players[i].exp = 1;
                    players[i].save.saved = 0;
                }
            }
        }
        init_game_cam(0);
        ExitState = 0;
        GetRightPath();
    } else {
        LoadStage();
        recorded_wave = -1;
    }
    BGMusicStart();
    SetPlayerWindows(0);
    StdCamInit(comeback);
    do_items();
    do_enemies();
    init_wave_timer();
    init_thermometer();
    BGMusicUpdate();
    if (CurWorld != 12)
        lbl_00BCD840 = 300;
    if (CurWorld == 13) {
        pp = players;
        for (i = 0; i < 4; i++, pp++) {
            if (pp->state == 1)
                pp->save_backup = pp->save;
        }
    }
}
