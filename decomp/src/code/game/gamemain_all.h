/* code\game\gamemain.c from reset_game_data on, as one source the gamemain
 * units from 0x471A0 include, each keeping the functions in its .text range
 * (objfix drops the copies of the others). Compiling them together gives
 * reset_game_data, an esi/eax register-argument static, the convention
 * ResetModels and game_main call it with; statics.txt exports it.
 * init_over and do_over, statics only game_main calls, are global here so
 * cl keeps them. SetPlayerVars is in gamemain.9b.c, init_next_level in
 * gamemain.11.c and game_main in gamemain.12.c. */
#include "shared/gdl_static.h"
#include "game/gamemain.h"
#include "shared/gamedefs.h"
#include "shared/fakelib.h"

#define printf ((void (*)())AudioEndGame)

/* PDB FontMessage, only the text pointer used here. */
struct FontMessage {
    int pad[4];
    char *text;                              /* 0x10 */
};

extern int game_mode;
extern int bongs;
extern int active_players;
extern int optmenu_disable;
extern unsigned __int64 AuxLevels;
extern volatile unsigned int vb_counter;
extern struct mbnode *Compass;
extern int white_tex;
extern int hilite_tex;
extern int button_x_tex;
extern int button_tri_tex;
extern int button_sq_tex;
extern int button_o_tex;
extern int button_l_tex;
extern int button_r_tex;
extern int button_u_tex;
extern int button_d_tex;
/* Communal globals with no name yet: the speech queue length (sounds.c),
 * the game-over timer and attract flag (attract.c), the all-exits-open flag
 * and the exits shown (items.c, tower.c). */
extern int lbl_00BED368;
extern int lbl_00BD4D64;
extern int lbl_001335AC;
extern int lbl_00136240;
extern int lbl_00136A4C;
/* Strings in gamemain.obj's .data, between its variables. */
extern char lbl_0011D820[];
extern char lbl_0011D83C[];
extern char lbl_0011D850[];
extern char lbl_0011D860[];
extern char lbl_0011D86C[];
extern char lbl_0011D878[];
extern char lbl_0011D884[];
extern char lbl_0011D890[];
extern char lbl_0011D89C[];
extern char lbl_0011D8A8[];
extern char lbl_0011D8B4[];
extern char lbl_0011D8C0[];
extern char lbl_0011D8CC[];
extern char lbl_0011D8DC[];
extern char lbl_0011D8F8[];

int LoadValidWave(int wave, int a);
int GauntLoadWorld(int wave, int preload_model);
void ResetWorlds(struct mbnode *parent);
void reset_players(void);
void ResetEnemies(void);
void ResetItems(void);
void ResetPlayerControls(void);
void BossInit(void);
void BossCameraInit(void);
void GameCameraInit(void);
void AudioStopAll(void);
void AudioGameOver(void);
void inactivate_player(int pnum);
void TriggerCameraEnd(void);
float SetDrawStringScale(float scale);
float RestoreDrawStringScale(void);
struct FontMessage *DrawStringText(int x, int y, int font, int color, int msg, int idx, ...);
int init_attract_mode(int mode);
void EndFireScroll(void);
void SumnerEnd(void);
void Randomize(int seed);
void ResetPlayerMissiles(void);
void ClearAllPlyrData(void);
void ResetClock(void);
void vibrators_off(void);
void WorldRestoreInitState(void);
void MBOX_ResetUnlockedModels(int level);
void ResetTexmods(void);
void InitErrors(int errline, int max_scroll_err);
void SelectLoadStart(void);
int SelectLoadDone(void);
void FatalErrorC(const char *str, unsigned int color);
void FontInitSpecial(char *name, int n);
void ShopLoadData(void);
void LoadItems(void);
int LoadGauntWorldStart(int level);
int ResetModels(int wave, int loadplayers, int preload_model);

GDL_STATIC int reset_game_data(int wave, int loadplayers, int preload_model)
{
    node_mem_size = BytesFree();
    CurWorld = -1;
    if (wave == TowerWave)
        LoadValidWave(TowerWave, 0);
    else if (wave >= 0)
        preload_model = GauntLoadWorld(wave, preload_model);
    node_mem_size -= BytesFree();
    did_action = 0;
    show_path_flag = 0;
    lost_timer2 = 0;
    lost_timer1 = 0;
    ResetWorlds(0);
    reset_players();
    ResetEnemies();
    ResetItems();
    ResetPlayerControls();
    BossInit();
    BossCameraInit();
    GameCameraInit();
    return preload_model;
}

void init_over(void)
{
    int i;

    game_mode = 0x4014;
    paused = 0;
    BGMusicStop();
    AudioStopAll();
    AudioEndGame();
    lbl_00BD4D64 = 240;
    bongs = 0;
    for (i = 0; i < 4; i++)
        inactivate_player(i);
    active_players = 0;
    TriggerCameraEnd();
}

void do_over(void)
{
    int old;
    int len;
    int pause;
    struct FontMessage *msg;

    pause = paused;
    old = bongs;
    bongs += vb_elapsed;
    len = (bongs - 60) >> 3;
    if (old < 60 && bongs >= 60)
        AudioGameOver();
    if (len < 0)
        len = 0;
    else if (len > 9)
        len = 9;
    SetDrawStringScale(2.0f);
    msg = DrawStringText(-256, 120, 6, 0xffffff, 169, 0);
    RestoreDrawStringScale();
    msg->text[len] = 0;
    if (!pause) {
        lbl_00BD4D64 -= vb_elapsed;
        if (lbl_00BD4D64 <= 0) {
            tower_model = -1;
            select_model = -1;
            titlescreen_model = -1;
            BGMusicStop();
            LastFinishedWorld = -1;
            LastFinishedLevel = -1;
            lbl_001335AC = 1;
            init_attract_mode(0x8002);
        }
    }
}

int ResetModels(int wave, int loadplayers, int preload_model)
{
    int ret;

    EndFireScroll();
    AudioEndGame();
    Compass = 0;
    SumnerEnd();
    BGMusicStop();
    optmenu_disable = 0;
    Randomize(0x12d687);
    lbl_00BED368 = 0;
    ResetPlayerMissiles();
    ClearAllPlyrData();
    ResetClock();
    vibrators_off();
    if (AuxLevels & 0x10)
        GauntInitWorldData();
    if (tower_model >= 0) {
        WorldRestoreInitState();
        MBOX_ResetUnlockedModels(2);
        AtreeInitLists(2);
        ResetTexmods();
        ret = reset_game_data(wave, loadplayers, preload_model);
    } else if (preload_model < 0) {
        printf(lbl_0011D820, wave, BytesFree());
        if (wave >= 0 && wave != TowerWave)
            EndTower();
        InitErrors(2, -1);
        if (wave == TowerWave && !(game_mode & 0x8000)) {
            MBOX_ResetUnlockedModels(2);
            AtreeInitLists(2);
        } else {
            MBOX_ResetUnlockedModels(1);
            AtreeInitLists(1);
        }
        printf(0, 0, 0, 0, 0, 0, 0);
        ResetTexmods();
        GameDataInit();
        printf(lbl_0011D83C, BytesFree());
        ret = reset_game_data(wave, loadplayers, -1);
        printf(lbl_0011D850, BytesFree());
    } else {
        MBOX_ResetUnlockedModels(2);
        AtreeInitLists(2);
        printf(0, 0, 0, 0, 0, 0, 0);
        ResetTexmods();
        ret = reset_game_data(wave, loadplayers, preload_model);
    }
    TransitionBlit = 0;
    white_tex = MBOX_FindTexture(lbl_0011D860, 0);
    hilite_tex = MBOX_FindTexture(lbl_0011D86C, 0);
    button_x_tex = MBOX_FindTexture(lbl_0011D878, 0);
    button_tri_tex = MBOX_FindTexture(lbl_0011D884, 0);
    button_sq_tex = MBOX_FindTexture(lbl_0011D890, 0);
    button_o_tex = MBOX_FindTexture(lbl_0011D89C, 0);
    button_l_tex = MBOX_FindTexture(lbl_0011D8A8, 0);
    button_r_tex = MBOX_FindTexture(lbl_0011D8B4, 0);
    button_u_tex = MBOX_FindTexture(lbl_0011D8C0, 0);
    button_d_tex = MBOX_FindTexture(lbl_0011D8CC, 0);
    InitGameTimers();
    InitLighting(0);
    return ret;
}

void LoadTowerAndSelect(void)
{
    unsigned int timeout = vb_counter + 900;

    if (select_model < 0) {
        ResetModels(-1, 0, -1);
        SelectLoadStart();
        while (!SelectLoadDone()) {
            if (vb_counter > timeout)
                FatalErrorC(lbl_0011D8DC, 0x8000);
        }
    }
    if (tower_model < 0) {
        ResetModels(TowerWave, 1, -1);
        FontInitSpecial(lbl_0011D8F8, 8);
        ShopLoadData();
        LoadItems();
        tower_model = LoadGauntWorldStart(TowerWave);
        if (!lbl_00136240)
            lbl_00136A4C = 0;
    } else {
        ResetModels(-1, 1, -1);
    }
}
