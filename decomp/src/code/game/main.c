/* code\game\main.c, whole retail file: 0x565B0-0x56C20 (main_init,
 * test_movies, DefunctThreads, GauntletMain). sendPlayerPos is empty and was
 * folded; the static playMovie was dropped by /OPT:REF. */
#include "game/main.h"
#include "shared/gdl_int.h"

/* Strings in main.obj's .data. */
extern char lbl_0011ECAC[]; /* "Initializing memory...\n" */
extern char lbl_0011ECC4[]; /* "Free memory %d K,  %d MB " */
extern char lbl_0011ECE0[]; /* "Loading audio...\n" */
extern char lbl_0011ECF4[]; /* "Initializing controls...\n" */
extern char lbl_0011ED10[]; /* "Initialization Done. MEM=%d\n" */

/* The buffer MBInit passes to the same folded debug call. */
extern char lbl_00BA7F60[];

void main_init(char **argv)
{
    char tbuf[32];

    default_options();
    ResetClock();
    printf(lbl_0011ECAC);
    InitMemHandler();
    init_psx2(*argv);
    AdsAllocBuffer();
    pbLoadPalettes();
    sprintf(tbuf, lbl_0011ECC4, MEM_BYTES / 1024, MEM_BYTES / (1024 * 1024));
    printf(tbuf);
    InitErrors(2, -1);
    text_init();
    MBInit();
    printf(lbl_0011ECE0);
    LoadAudioData();
    printf(lbl_0011ECF4);
    InitControls();
    MBWindowSetHang(3.1415927f / 3);
    LockModels(0);
    MAIN_EMPTY_FN(0x145, lbl_00BA7F60, 0);
    printf(lbl_0011ED10, BytesFree());
}

void test_movies(void)
{
    LockMem(1);
    while (dbg_test_movies) {
        if (test_movie_idx1 >= 0) {
            PlayVQMovie(movie_list1[test_movie_idx1]);
            FreeUnlockedMem(1);
            if ((unsigned int)(OptionEdges >> 32) & 0x10000000)
                test_movie_idx1--;
            else
                test_movie_idx1++;
            if (test_movie_idx1 >= sizeof(movie_list1) / sizeof(movie_list1[0])) {
                test_movie_idx1 = -1;
                test_movie_idx2 = 0;
            } else if (test_movie_idx1 < 0)
                test_movie_idx2 = 24;
        } else {
            if (test_movie_idx2 < 0)
                test_movie_idx2 = 0;
            PlayVQMovie(movie_list2[test_movie_idx2]);
            FreeUnlockedMem(1);
            if ((unsigned int)(OptionEdges >> 32) & 0x10000000)
                test_movie_idx2--;
            else
                test_movie_idx2++;
            if (test_movie_idx2 >= sizeof(movie_list2) / sizeof(movie_list2[0])) {
                test_movie_idx2 = -1;
                test_movie_idx1 = 0;
            } else if (test_movie_idx2 < 0)
                test_movie_idx1 = 5;
        }
        if ((unsigned int)(OptionEdges >> 32) & 0x40000)
            break;
        if (AuxLevels & 4)
            break;
    }
}

void DefunctThreads(unsigned int Flags)
{
    if (Flags & 1)
        pbPulseTime();
    if (Flags & 2)
        serve_io();
    if (Flags & 4)
        adsPoll();
}

/* GauntletMain. The communal .bss and main.c's .bss keep lbl_ names; the
 * PDB names come from each address's delta to a named neighbour: 0x70370
 * (Lookouts) for main_state, static_anim and FlyByFrameCounter, 0x70380
 * (BossCamMode) for FlyByStartTime, 0x5A588 (InFlyBy, the newcam static) for
 * main.c's own .bss, 0x5A4F8 (dbg_test_movies) for main.c's .data. */
extern int lbl_00BCDF8C;
extern struct atreelist *lbl_00BCDF88;
extern int lbl_00BCDF84;
extern unsigned int lbl_00BEDBD4; /* 4 bytes (src/common/streambuf.c) */
extern int lbl_00136240;
extern unsigned int lbl_00136250;
extern int lbl_00136254;
extern int lbl_0013625C;
extern char lbl_001335A4;
extern int lbl_00135448;
extern int lbl_0011ED30;
#define main_state lbl_00BCDF8C
#define static_anim lbl_00BCDF88
#define FlyByFrameCounter lbl_00BCDF84
#define FlyByStartTime lbl_00BEDBD4
#define DemoMode lbl_00136240
#define FrameCounter lbl_00136250
#define view_mode lbl_00136254
#define newcam lbl_0013625C  /* GauntletMain's static local */
#define InFlyBy lbl_001335A4
#define DoPrintTiming lbl_00135448
#define new_camera_switch lbl_0011ED30

extern unsigned int lbl_0012ED1C;   /* colour for the next fatal error */
extern char lbl_0012BAE8[];         /* "3.5", the version string */
extern float lbl_0014E320[4];
extern int *lbl_00B89168;           /* the memory base */

/* Strings in main.obj's .data. */
extern char lbl_0011ED34[];         /* "Gauntlet" */
extern char lbl_0011ED40[];
extern char lbl_0011ED48[];
extern char lbl_0011ED58[];
extern char lbl_0011ED68[];
extern char lbl_0011ED78[];
extern char lbl_0011ED88[];
extern char lbl_0011EDA8[];
extern char lbl_0011EDB4[];
extern char lbl_0011EDBC[];
extern char lbl_0011EDF0[];
extern char lbl_0011EDF8[];
extern char lbl_0011EE14[];
extern char lbl_0011EE30[];
extern char lbl_0011EE4C[];

struct atreelist;
struct critinst;

extern unsigned char pbReachedMainLoop;
extern int paused;
extern int EnableTimers;
extern int attract_wave;
extern int newcam_mode;
extern int game_mode;
extern int BossCamMode;
extern struct critinst *BossCritInst;
extern float unitmat[4][4];

int LoadModel(char *dir, struct atreelist **atreelist, int dotexmodinit, int preload_model);
void *MBOX_NewBlit(char *name, int x, int y);
void MBEndFrame(void);
void MBOX_ResetUnlockedModels(int level);
void ControlsUpdate(void);
void game_init_once(void);
void OptionsSetup(void);
void FontInit(void);
void LoadFonts(void);
void ReadControls(void);
void AtreeAlloc(int anodemax, int animmax);
void InitMenu(int mode);
void game_init_data(void);
void init_attract_mode(int mode);
unsigned int pbGetCPUTime(void);
void srand(unsigned int seed);
void ClockOncePerFrame(void);
void PlayerControls(void);
void ScreenSaver(void);
int DoOptions(void);
void AudioQueUpdate(void);
void AudioPoll(int force);
int MainMenu(void);
void AtreeInitLists(int level);
void DebugCamUpdate(void);
void DoLighting(int init);
void game_main(void);
int TriggerCamUpdate(void);
void DebugCamExtract(void);
void do_camera(void);
int BossCameraUpdate(void);
void StdCamUpdate(void);
void MBCameraUpdate(float *pos, float (*uvs)[4]);
void UpdateCompass(void);
void TimerPrint(void);
gdl_ulong32 __stdcall GetTickCount(void);

int GauntletMain(int argc, char **argv)
{
    struct atreelist *atree_data;

    pbPulseTime();
    lbl_0012ED1C = 0xFF;
    main_state = 0;
    main_init((char **)lbl_0011ED34);
    LoadModel(lbl_0011ED40, 0, 0, -1);
    MBOX_NewBlit(lbl_0011ED48, 0, 0);
    MBOX_NewBlit(lbl_0011ED58, 256, 0);
    MBOX_NewBlit(lbl_0011ED68, 0, 256);
    MBOX_NewBlit(lbl_0011ED78, 256, 256);
    MBEndFrame();
    MBEndFrame();
    MBOX_ResetUnlockedModels(0);
    ControlsUpdate();
    printf(lbl_0011ED88, lbl_0012BAE8);
    game_init_once();
    OptionsSetup();
    printf(lbl_0011EDA8);
    LoadModel(lbl_0011EDB4, &static_anim, 1, -1);
    FontInit();
    LoadFonts();
    printf(lbl_0011EDBC, BytesFree(), lbl_00B89168, lbl_00B89168 + MEM_BYTES / 4);
    ReadControls();
    if ((unsigned int)(OptionEdges >> 32) & 0x2000000)
        dbg_test_movies = 1;
    else
        dbg_test_movies = 0;
    if (dbg_test_movies)
        test_movies();
    if (view_mode) {
        AtreeAlloc(1024, 1024);
        LoadModel(lbl_0011EDF0, &atree_data, 1, -1);
        InitMenu(2);
    } else {
        printf(lbl_0011EDF8);
        game_init_data();
        LockModels(1);
        init_attract_mode(-1);
    }
    printf(lbl_0011EE14, BytesFree());
    lbl_0012ED1C = 0xFF0000;
    pbReachedMainLoop = 1;
    for (;;) {
        pbPulseTime();
        srand(pbGetCPUTime() >> 3);
        paused = 0;
        main_state = 2;
        ClockOncePerFrame();
        printf();
        main_state = 3;
        PlayerControls();
        if (!DemoMode)
            printf();
        main_state = 11;
        ScreenSaver();
        main_state = 4;
        if (DoOptions())
            paused = 1;
        main_state = 5;
        AudioQueUpdate();
        AudioPoll(1);
        if (view_mode) {
            main_state = 6;
            if (MainMenu()) {
                attract_wave = -1;
                MBOX_ResetUnlockedModels(0);
                AtreeInitLists(0);
                printf(lbl_0011EE30);
                LoadModel(lbl_0011EE4C, &static_anim, 1, -1);
                FontInit();
                LoadFonts();
                game_init_data();
                LockModels(1);
                init_attract_mode(0x8004);
                view_mode = 0;
            }
            DebugCamUpdate();
        } else {
            main_state = 7;
            DoLighting(0);
            main_state = 8;
            game_main();
            main_state = 9;
            if (!TriggerCamUpdate()) {
                if (game_mode == 0x8009 || game_mode == 0x400B || game_mode == 0x4012) {
                    MBCameraUpdate(lbl_0014E320, unitmat);
                } else if (game_mode == 0x4013 || game_mode == 0x400D || game_mode == 0x4017) {
                    if (!BossCameraUpdate())
                        do_camera();
                } else if (newcam_mode == 1) {
                    if (!newcam) {
                        DebugCamExtract();
                        newcam = 1;
                    }
                    DebugCamUpdate();
                } else {
                    newcam = 0;
                    if (game_mode & 0x8000) {
                        newcam_mode = 0;
                        do_camera();
                    } else if (BossCritInst) {
                        newcam_mode = 0;
                        if (!BossCameraUpdate())
                            do_camera();
                    } else {
                        BossCamMode = 0;
                        if (!new_camera_switch) {
                            newcam_mode = 0;
                            do_camera();
                        } else {
                            newcam_mode = 2;
                            StdCamUpdate();
                        }
                    }
                }
            }
            UpdateCompass();
        }
        if (DoPrintTiming)
            TimerPrint();
        EnableTimers = !paused;
        printf();
        MBEndFrame();
        serve_io();
        FrameCounter++;
        if (InFlyBy && FrameCounter > 1) {
            if (FrameCounter == 2)
                FlyByStartTime = GetTickCount();
            else
                FlyByFrameCounter++;
        }
    }
}
