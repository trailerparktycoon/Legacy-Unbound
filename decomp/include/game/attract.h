/* code\game\attract.c: types and declarations its units share (lane game-af). */
#ifndef GAME_ATTRACT_H
#define GAME_ATTRACT_H

#include <stdio.h>
#include "shared/fakelib.h"
#include "shared/gdl_int.h"
#include "shared/gamedefs.h"

#define DBG ((void (*)())AudioEndGame)

struct blitinst;

/* attract_tab: the sequence, a mode and its argument. */
struct attract_step {
    int mode;
    int arg;
};

/* screen_list: one 2D attract screen. */
struct screen2d_def {
    char model[0x20];
    char blitname[0x14];
    int time;
    int font;
    char stream[0x10];
    int streamarg;
};

/* The XDK's LD_LAUNCH_DASHBOARD. */
struct launch_dashboard {
    gdl_ulong32 dwReason;
    gdl_ulong32 dwContext;
    gdl_ulong32 dwParameter1;
    gdl_ulong32 dwParameter2;
    unsigned char Reserved[3072 - 16];
};
typedef char launch_dashboard_size_check[sizeof(struct launch_dashboard) == 3072 ? 1 : -1];

struct str43 { char c[0x43]; };
struct str18 { char c[0x18]; };
struct str11 { char c[0x11]; };

enum e_mode {
    MA_CREDITS = 0x8000,
    MA_TITLEMOVIE = 0x8001,
    MA_MOVIE = 0x8002,
    MA_INSTRUCT = 0x8003,
    MA_SCREEN2D = 0x8004,
    MA_CONTEST = 0x8005,
    MA_DEMO = 0x8006,
    MA_HSTABLE = 0x8007,
    MA_FLYBY = 0x8008,
    MA_TITLESCREEN = 0x8009
};

void text_clear(void);
void InitErrors(int a, int b);
void ClearErrors(void);
void ResetModels(int wave, int a, int preload);
void init_moving_objects(int flag);
int any(unsigned int mask);
int any_level(unsigned int mask);
int start_no_assignment(void);
int LoadGauntWorldDone(int a, int b);
int LoadGauntWorldStart(int level);
void AudioStreamStop(void);
void AudioStreamStart(char *name, int arg);
void AudioStopAll(void);
void AudioReset(int force);
void AudioSelect(int n);
void AudioCursorSelect(void);
void AudioPlayerStart(int p);
int AudioStillLoading(int n);
void SetMaxFPS(int fps);
void AllocMBMem(void);
void PlayVQMovie(char *name);
void GauntWorldInit(void);
void GauntInitWorldData(void);
void InitCamera(int n);
struct blitinst *MBOX_NewBlit(char *name, int x, int y);
void MBOX_NewObject(char *name, void *mat, struct mbnode *parent, int b);
int MBOX_FindTexture(char *name, struct TEXDEF **tex);
struct blitinst *MBNewBlit(struct mbnode *node, int tex, int x, int y, int w, int h);
void MBBlitSetHide(struct blitinst *b, int hide);
void MBBlitSetZ(struct blitinst *b, float z);
void MBBlitSetAlpha(struct blitinst *b, int alpha);
void MBBlitSetTex(struct blitinst *b, int tex, int frame);
struct blitinst *MBRemoveBlit(struct blitinst *b);
void MBWindowSetHang(float hang);
int MBGetTexMipK(void);
void MBSetTexMipK(int k);
int LoadModel(char *name, struct atreelist **atreelist, int dotexmodinit, int preload_model);
void FontInitSpecial(char *name, int n);
#include "game/fontmsg.h"
void DrawGlowText(int x, int y, float scale, char *str);
void DrawGlowTextMLines(int x, int y, float scale, char *str);
void wait_vb(int n);
void EndTower(void);
void controls_remove_active_player(int p);
int controls_first_active_player(void);
int new_start(int p);
void init_targets(void);
void ProcessEffects(void);
int NextAttractWave(int wave);
int XBOX_VerifySavePossible(void);
void DisableSaveLoad(void);
int XBOX_GetUserDialogResponse(char *msg, char **choices, int n);
gdl_ulong32 __stdcall XLaunchNewImageA(const char *path, void *data);
gdl_ulong32 __stdcall GetTickCount(void);
void TitleMenuInit(int p);
void TitleMenuEnd(void);
int TitleMenu(int arg);
int FireScrollActive(void);
void SelectLoadStart(void);
int SelectLoadDone(void);
void init_player_select(int a);
void HintMenu(int a);

extern int game_mode;
extern int paused;
extern int skip_wave;
extern int ExitState;
extern int bongs;
extern int start_game;
extern int attract_audio_flag;
extern unsigned __int64 AuxLevels;
extern unsigned __int64 AuxEdges;
extern float SPF;
extern float Time;
extern int vb_elapsed;
extern int vb_elapsed_ctl;
extern int low_res;
extern int menu_on;
extern int newcam_mode;
extern int LastFinishedWorld;
extern int LastFinishedLevel;
extern int TowerCounter;
extern int ValidObj;
extern int optmenu_active;
extern int titlemenu_startgame;
extern int controls_poll_mtap;
extern float unitmat[];

/* The file's .data (src/data/code/game/attract*.c and asm). */
extern int attract_wave;
extern int loading_model;
extern int preload_model;
extern int loading_wave;
extern int preload_wave;
extern int attract_movie_idx;
extern char *attract_movies[5][4];
extern int screenblitxy[4][2];
extern char *credit_text[0x5C];
extern char *credit_text2[0x28];
extern char *credit_text3[0xA];
extern int titlescreen_model;
extern struct attract_step lbl_001172B8[12];
extern struct screen2d_def lbl_00117498[][4];
extern float lbl_001185E4;
extern int lbl_00118680;
#define attract_tab lbl_001172B8
#define screen_list lbl_00117498
#define titleblit_z lbl_001185E4

/* Strings. */
extern char lbl_00117298[];
extern char lbl_001172A0[];
extern char lbl_00117448[];
extern char lbl_00117458[];
extern char lbl_00117468[];
extern char lbl_00117858[];
extern char lbl_00117864[];
extern char lbl_00117870[];
extern char lbl_00117878[];
extern struct str43 lbl_00117938;
extern struct str18 lbl_0011797C;
extern struct str11 lbl_00117994;
extern char lbl_001179F4[];
extern char lbl_00117A04[];
extern char lbl_00117A10[];
extern char lbl_00117A1C[];
extern char lbl_00117A28[];
extern char lbl_00117A30[];
extern char lbl_00117A38[];
extern char lbl_00117A48[];
extern char lbl_001185D4[];
extern char lbl_001185E8[];
extern char lbl_001185F4[];
extern char lbl_00118608[];
extern char lbl_00118610[];
extern char lbl_00118620[];
extern char lbl_00118630[];
extern char lbl_00118638[];
extern char lbl_00118640[];
extern char lbl_0011864C[];
extern char lbl_0011865C[];
extern char lbl_00118668[];
extern char lbl_00118684[];
extern char lbl_00118690[];
extern char lbl_0011869C[];
extern char lbl_0012BAE8[];

/* Unnamed game globals. */
extern int lbl_00136248;
extern int lbl_00136250;
extern int lbl_00136A4C;
extern int lbl_00BCD840;
extern unsigned int lbl_00BCDF84;
extern int lbl_00BD4BA0;
extern int lbl_00BD4BAC;
#define lbl_00BD4D44 (Options.startwave)
extern int lbl_00BD4D64;
extern unsigned int lbl_00BEAD80;
/* The high word of OptionEdges (0xBEAEF0, 8 bytes): JoyAnyLevel. */
extern unsigned __int64 OptionEdges;
#define lbl_00BEAEF4 (((unsigned int *)&OptionEdges)[1])
extern unsigned int lbl_00BEAF50[4]; /* JoyEdges, each pad's new presses (controls_whole.c) */
extern int lbl_00BEDBC0;
extern unsigned int lbl_00BEDBC4;
extern char *lbl_00BEDBC8;
extern int lbl_00BEDBCC;
extern int lbl_00BEDBD0;
extern unsigned int lbl_00BEDBD4;
extern int lbl_00BEDBD8;
extern int lbl_00BEDBDC;
#define FrameCounter lbl_00136250
#define FlyByFrameCounter lbl_00BCDF84
#define attract_idx lbl_00BEDBC0
#define FlyByTotalTime lbl_00BEDBC4
#define attract_movie_name lbl_00BEDBC8
#define attract_mode lbl_00BEDBCC
#define FlyByStartTime lbl_00BEDBD4
#define attract_done lbl_00BEDBD8
#define attract_timer lbl_00BD4D64

/* The file's .bss. */
extern int lbl_0013352C;
extern int lbl_00133530;
extern struct blitinst *lbl_00133534;
extern int lbl_00133538;
extern int lbl_0013353C;
extern int lbl_00133540;
extern int lbl_00133544;
extern int lbl_00133548;
extern int lbl_0013354C;
extern int lbl_00133550;
extern int lbl_00133554;
extern struct blitinst *lbl_00133558[4];
extern int lbl_00133568;
extern int lbl_00133570;
extern int lbl_00133574;
extern float lbl_00133578;
extern struct blitinst *lbl_0013357C;
extern struct blitinst *lbl_00133580[4];
extern int lbl_00133590;
extern int lbl_00133594;
extern int lbl_00133598;
extern int lbl_0013359C;
extern int lbl_001335A0;
extern char lbl_001335A4;
extern int lbl_001335A8;
extern int lbl_001335AC;
extern int lbl_001335B0;
extern int lbl_001335B4;
extern int lbl_001335B8;
extern struct blitinst *lbl_001335BC;
extern int lbl_001335C0;
extern int lbl_001335C4;
extern int lbl_001335C8;
extern unsigned char lbl_001335CC;
extern int lbl_001335E0;
extern int lbl_001335E4;
extern int lbl_001335E8;
extern int lbl_001335EC;
#define screen2dloaddelay lbl_0013352C
#define screen2dloaddone lbl_00133530
#define titleglow lbl_00133534
#define screen2d_vmu_state lbl_00133538
#define cur_screen2d_table lbl_0013353C
#define screen2d_vmu_ok lbl_00133540
#define screen2d_slot lbl_00133544
#define screen2d_timer lbl_00133548
#define screen2dtime lbl_0013354C
#define screen2dtimeleft lbl_00133550
#define cur_screen2d_idx lbl_00133554
#define screen2dblit lbl_00133558
#define screen2dmodel lbl_00133568
#define timer3 lbl_00133570
#define time_for_mc_check lbl_00133574
#define FlyFrameRate lbl_00133578
#define cur_screen2d_scrolltex lbl_0013357C
#define titleblit lbl_00133580
#define screen2d_port lbl_00133590
#define titlescreen_timeout lbl_00133594
#define menu_firstactive lbl_00133598
#define cred_model lbl_0013359C
#define credits_scroll lbl_001335A0
#define InFlyBy lbl_001335A4
#define attract_count lbl_001335A8
#define fail_movie_show lbl_001335AC
#define did_mc_check lbl_001335B0
#define force_audio_reset lbl_001335B4
#define did_show_version lbl_001335B8
#define logo_blit lbl_001335BC
#define init_movie_state lbl_001335C0
#define movie_table lbl_001335C4
#define game_movie_state lbl_001335C8
#define sFBWatchInit lbl_001335CC
#define did_titlesound lbl_001335E0
#define titleglow_texidx lbl_001335E4
#define titleglow_frame lbl_001335E8
#define titleglow_fade lbl_001335EC

int attract_advance(int nostart);
void do_check_mc(void);
int scroll_credits(void);
int init_attract_mode(int mode);

#endif
