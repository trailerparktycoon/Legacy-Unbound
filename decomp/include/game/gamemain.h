/* code\game\gamemain.c: the game loop's setup and teardown. */
#ifndef GAME_GAMEMAIN_H
#define GAME_GAMEMAIN_H

struct blitinst;
struct mbnode;
struct TEXDEF;

/* gamemain.c data. */
extern int oldfps;
extern int LastFinishedWorld;
extern int LastFinishedLevel;
extern struct blitinst *TransitionBlit;

/* Model indices other files keep (tower.c, select.c, the title screen). */
extern int tower_model;
extern int select_model;
extern int titlescreen_model;

/* gamemain.c communal globals (symbols_manual.txt, lane game-go). sounds.c
 * still refers to some of them by address, so those keep the lbl_ names. */
#define CurWorld lbl_00BD4C00
#define end_of_stage lbl_00BD4C18
#define StopTime lbl_00BD4C40
#define start_of_stage lbl_00BD4CF0
#define BossType lbl_00BED088
extern int CurWorld;
extern int end_of_stage;
extern int StopTime;
extern int start_of_stage;
extern int skip_wave;
extern int show_path_flag;
extern int lost_timer1;
extern int lost_timer2;
extern float OldEnemyShrink;
extern float EnemyShrink;
extern int node_mem_size;
extern int soft_reset[4];
extern int did_action;
extern int ActivePlayerMask;
extern int game_wave;

extern int frame_main;
extern int low_res;
extern int max_health;
extern int gore_level;
extern int codes_enabled;

/* gamemain.c file data: the final stats screen. */
extern int tbuf_generators[4];
extern struct blitinst *stats_bg_blit[4];
extern int tbuf_step[4];
extern int tbuf_playtime[4];
extern int tbuf_timer[4];
extern int tbuf_treasures[4];
extern int tbuf_enemies[4];
extern int stat_lx[4];
extern int stat_cx[4];
extern int stat_rx[4];
extern int stat_ty[4];
extern int stat_yoff[7];
extern int ResetCount;

/* Other files' data. */
extern int language;
extern int recording_now;
extern int PlayerWindowsHidden;
extern int paused;
extern int vb_elapsed;
extern int recorded_wave;
extern int first_wave;
extern int TowerWave;
extern int BossType;
extern int menu_on;

int SetMaxFPS(int fps);
int next_world(void);
int CheckSoftReset(void);
void SetPlayerVars(void);
void GameDataInit(void);
void LockModels(int level);
void AllocMBMem(void);
void LoadTowerDone(void);
void EndTower(void);
void TransitionBlitShow(int fullscreen);
void TransitionBlitHide(void);
void init_moving_objects(int p_flag);
void game_init_once(void);
void game_init_data(void);
int do_stats_display(void);

void InitPlayerControls(void);
void ReadControls(void);
void AnimInit(void);
void AtreeInitLists(int level);
void InitGameTimers(void);
void StatInitFlags(void);
void InitLighting(int inworld);
void CountNumDemos(void);
void reset_attract_mode(void);
void setup_audio(void);
int AudioStillLoading(int wait);
void DefunctThreads(unsigned int Flags);
void init_players(void);
void InitPlyrData(void);
void setup_player_models(void);
void UnloadWeaponsPowerups(void);
void LoadPowerups(char *desc);
void LoadWeapons(void);
void GauntInitWorldData(void);
int sprintf(char *buf, const char *fmt, ...);
#include "game/fontmsg.h"
int FontStringWidth(char *s, int font, float scale);
void WritePlayerInfo(int which);
void DoAudioTallySFX(int on);
void ShopMusicEnd(void);
struct blitinst *MBRemoveBlit(struct blitinst *blit);

void LoadWorldData(int wave);
int NextWorldLevel(int advance);
int BytesFree(void);
void InitWorlds(void);
void InitEnemies(void);
void InitItems(void);
void CritterInit(void);
void MBOX_LockModels(int level);
void AtreeListLock(int level);
void AtreeAlloc(int anodemax, int animmax);
void LoadGauntWorldDone(int a, int b);
void BGMusicStop(void);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
struct blitinst *MBNewBlit(struct mbnode *node, int texidx, int x, int y, int width, int height);
void MBBlitSetSize(struct blitinst *blit, int width, int height);
void MBBlitSetZ(struct blitinst *blit, float z);
void MBBlitSetAlpha(struct blitinst *blit, unsigned int alpha);
void MBBlitSetHide(struct blitinst *blit, int hide);

#endif
